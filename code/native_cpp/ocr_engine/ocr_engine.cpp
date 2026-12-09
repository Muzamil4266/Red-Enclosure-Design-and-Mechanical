// ocr_engine.cpp - Red Enclosure native OCR engine.
// PP-OCR text detection (DB) + text recognition (CTC) on ONNX Runtime.
// Pure C ABI for Python ctypes. Strings in/out are UTF-8.
//
// Exports:
//   int         ocr_init(det_model, rec_model, keys_txt, num_threads)   0 = ok, else error
//   int         ocr_set_options(det_limit_side, det_thresh, box_thresh, unclip_ratio, rec_batch)
//   char*       ocr_run_image(image_path)       JSON: [[[[x,y]x4],["text",score]], ...]  (free with ocr_free_string)
//   char*       ocr_run_rgb(rgb, width, height) same JSON, from a raw RGB24 buffer
//   const char* ocr_last_error()                do NOT free
//   void        ocr_free_string(char*)
//   void        ocr_shutdown()

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <memory>
#include <mutex>
#include <numeric>
#include <stdexcept>
#include <string>
#include <vector>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#define OCR_API extern "C" __declspec(dllexport)
#else
#define OCR_API extern "C" __attribute__((visibility("default")))
#endif

#include <onnxruntime_cxx_api.h>
#include <opencv2/core.hpp>
#include <opencv2/imgproc.hpp>

#define STB_IMAGE_IMPLEMENTATION
#define STBI_NO_STDIO
#define STBI_NO_HDR
#define STBI_NO_LINEAR
#include "stb_image.h"

namespace {

typedef std::array<cv::Point2f, 4> Quad;

// ---------------------------------------------------------------- UTF-8 / file helpers
#ifdef _WIN32
std::wstring widen(const std::string& s) {
  if (s.empty()) return std::wstring();
  int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0);
  std::wstring w((size_t)n, L'\0');
  MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), &w[0], n);
  return w;
}
std::wstring ort_path(const std::string& s) { return widen(s); }
FILE* open_read(const std::string& p) { return _wfopen(widen(p).c_str(), L"rb"); }
#else
std::string ort_path(const std::string& s) { return s; }
FILE* open_read(const std::string& p) { return fopen(p.c_str(), "rb"); }
#endif

bool read_file(const std::string& path, std::vector<unsigned char>& out) {
  FILE* f = open_read(path);
  if (!f) return false;
  fseek(f, 0, SEEK_END);
  long sz = ftell(f);
  fseek(f, 0, SEEK_SET);
  if (sz <= 0) { fclose(f); return false; }
  out.resize((size_t)sz);
  size_t got = fread(out.data(), 1, (size_t)sz, f);
  fclose(f);
  return got == (size_t)sz;
}

// ---------------------------------------------------------------- engine state
struct Engine {
  Ort::Env env{ORT_LOGGING_LEVEL_ERROR, "ocr_engine"};
  std::unique_ptr<Ort::Session> det, rec;
  std::string det_in, det_out, rec_in, rec_out;
  std::vector<std::string> chars;  // index 0 = CTC blank
  int det_limit = 1600;
  float det_thresh = 0.3f, box_thresh = 0.6f, unclip = 1.5f;
  int rec_batch = 6;
  int rec_h = 48;
};

std::unique_ptr<Engine> g_eng;
std::mutex g_mu;
std::string g_err;

std::unique_ptr<Ort::Session> make_session(Engine& e, const std::string& path, int threads) {
  Ort::SessionOptions so;
  so.SetIntraOpNumThreads(threads);
  so.SetInterOpNumThreads(1);
  so.SetExecutionMode(ExecutionMode::ORT_SEQUENTIAL);
  so.SetGraphOptimizationLevel(GraphOptimizationLevel::ORT_ENABLE_ALL);
  so.DisableCpuMemArena();  // sizes change per page: keep RAM low
  so.DisableMemPattern();
  auto p = ort_path(path);
  return std::make_unique<Ort::Session>(e.env, p.c_str(), so);
}

std::string input_name(Ort::Session& s) {
  Ort::AllocatorWithDefaultOptions a;
  return std::string(s.GetInputNameAllocated(0, a).get());
}
std::string output_name(Ort::Session& s) {
  Ort::AllocatorWithDefaultOptions a;
  return std::string(s.GetOutputNameAllocated(0, a).get());
}

char* dup_str(const std::string& s) {
  char* p = (char*)malloc(s.size() + 1);
  if (!p) return nullptr;
  memcpy(p, s.c_str(), s.size() + 1);
  return p;
}

// ---------------------------------------------------------------- detection (DB post-process)
void get_mini_box(const cv::RotatedRect& rr, Quad& out, float& sside) {
  cv::Point2f pts[4];
  rr.points(pts);
  std::vector<cv::Point2f> v(pts, pts + 4);
  std::sort(v.begin(), v.end(), [](const cv::Point2f& a, const cv::Point2f& b) { return a.x < b.x; });
  int i1, i2, i3, i4;
  if (v[1].y > v[0].y) { i1 = 0; i4 = 1; } else { i1 = 1; i4 = 0; }
  if (v[3].y > v[2].y) { i2 = 2; i3 = 3; } else { i2 = 3; i3 = 2; }
  out = {v[i1], v[i2], v[i3], v[i4]};
  sside = std::min(rr.size.width, rr.size.height);
}

float box_score(const cv::Mat& pred, const Quad& b) {
  int h = pred.rows, w = pred.cols;
  float minx = b[0].x, maxx = b[0].x, miny = b[0].y, maxy = b[0].y;
  for (int i = 1; i < 4; i++) {
    minx = std::min(minx, b[i].x); maxx = std::max(maxx, b[i].x);
    miny = std::min(miny, b[i].y); maxy = std::max(maxy, b[i].y);
  }
  int x0 = std::min(std::max((int)std::floor(minx), 0), w - 1);
  int x1 = std::min(std::max((int)std::ceil(maxx), 0), w - 1);
  int y0 = std::min(std::max((int)std::floor(miny), 0), h - 1);
  int y1 = std::min(std::max((int)std::ceil(maxy), 0), h - 1);
  if (x1 < x0 || y1 < y0) return 0.f;
  cv::Mat mask = cv::Mat::zeros(y1 - y0 + 1, x1 - x0 + 1, CV_8UC1);
  std::vector<cv::Point> poly(4);
  for (int i = 0; i < 4; i++) poly[i] = cv::Point((int)(b[i].x - x0), (int)(b[i].y - y0));
  std::vector<std::vector<cv::Point>> polys{poly};
  cv::fillPoly(mask, polys, cv::Scalar(1));
  cv::Mat roi = pred(cv::Rect(x0, y0, x1 - x0 + 1, y1 - y0 + 1));
  return (float)cv::mean(roi, mask)[0];
}

// order as TL, TR, BR, BL
Quad order_clockwise(const Quad& in) {
  std::vector<cv::Point2f> v(in.begin(), in.end());
  std::sort(v.begin(), v.end(), [](const cv::Point2f& a, const cv::Point2f& b) { return a.x < b.x; });
  cv::Point2f l0 = v[0], l1 = v[1], r0 = v[2], r1 = v[3];
  if (l0.y > l1.y) std::swap(l0, l1);  // l0 = top-left, l1 = bottom-left
  if (r0.y > r1.y) std::swap(r0, r1);  // r0 = top-right, r1 = bottom-right
  return {l0, r0, r1, l1};
}

std::vector<Quad> detect(Engine& e, const cv::Mat& bgr) {
  const int h = bgr.rows, w = bgr.cols;
  float ratio = 1.0f;
  int mx = std::max(h, w);
  if (mx > e.det_limit) ratio = (float)e.det_limit / (float)mx;
  int rh = (int)(std::round((h * ratio) / 32.0) * 32.0);
  int rw = (int)(std::round((w * ratio) / 32.0) * 32.0);
  rh = std::max(rh, 32);
  rw = std::max(rw, 32);

  cv::Mat rs;
  cv::resize(bgr, rs, cv::Size(rw, rh), 0, 0, cv::INTER_LINEAR);

  std::vector<float> in((size_t)3 * rh * rw);
  const float mean[3] = {0.485f, 0.456f, 0.406f};
  const float inv_std[3] = {1.0f / 0.229f, 1.0f / 0.224f, 1.0f / 0.225f};
  for (int y = 0; y < rh; y++) {
    const unsigned char* row = rs.ptr<unsigned char>(y);
    for (int x = 0; x < rw; x++) {
      for (int c = 0; c < 3; c++)
        in[(size_t)c * rh * rw + (size_t)y * rw + x] = ((row[x * 3 + c] / 255.0f) - mean[c]) * inv_std[c];
    }
  }

  Ort::MemoryInfo mi = Ort::MemoryInfo::CreateCpu(OrtArenaAllocator, OrtMemTypeDefault);
  std::array<int64_t, 4> shp{1, 3, rh, rw};
  Ort::Value t = Ort::Value::CreateTensor<float>(mi, in.data(), in.size(), shp.data(), shp.size());
  const char* inn[] = {e.det_in.c_str()};
  const char* outn[] = {e.det_out.c_str()};
  auto outs = e.det->Run(Ort::RunOptions{nullptr}, inn, &t, 1, outn, 1);
  auto si = outs[0].GetTensorTypeAndShapeInfo().GetShape();
  int oh = (int)si[si.size() - 2], ow = (int)si[si.size() - 1];
  cv::Mat pred(oh, ow, CV_32F, (void*)outs[0].GetTensorData<float>());

  cv::Mat bitmap;
  cv::compare(pred, e.det_thresh, bitmap, cv::CMP_GT);
  std::vector<std::vector<cv::Point>> cnts;
  cv::findContours(bitmap, cnts, cv::RETR_LIST, cv::CHAIN_APPROX_SIMPLE);

  std::vector<Quad> boxes;
  size_t n = std::min<size_t>(cnts.size(), 1000);
  for (size_t i = 0; i < n; i++) {
    cv::RotatedRect rr = cv::minAreaRect(cnts[i]);
    Quad mb;
    float ss;
    get_mini_box(rr, mb, ss);
    if (ss < 3.0f) continue;
    if (box_score(pred, mb) < e.box_thresh) continue;

    // unclip: for a rectangle the polygon offset equals the rectangle grown by d on every side
    float rw_ = rr.size.width, rh_ = rr.size.height;
    float peri = 2.0f * (rw_ + rh_);
    if (peri <= 0.f) continue;
    float d = (rw_ * rh_) * e.unclip / peri;
    cv::RotatedRect rr2(rr.center, cv::Size2f(rw_ + 2 * d, rh_ + 2 * d), rr.angle);
    Quad mb2;
    get_mini_box(rr2, mb2, ss);
    if (ss < 5.0f) continue;

    Quad q;
    for (int k = 0; k < 4; k++) {
      float x = std::round(mb2[k].x / (float)ow * (float)w);
      float y = std::round(mb2[k].y / (float)oh * (float)h);
      q[k] = cv::Point2f(std::min(std::max(x, 0.f), (float)w), std::min(std::max(y, 0.f), (float)h));
    }
    q = order_clockwise(q);
    int bw = (int)cv::norm(q[0] - q[1]);
    int bh = (int)cv::norm(q[0] - q[3]);
    if (bw <= 3 || bh <= 3) continue;
    boxes.push_back(q);
  }

  // reading order: top to bottom, then left to right (same rule as PaddleOCR)
  std::sort(boxes.begin(), boxes.end(), [](const Quad& a, const Quad& b) {
    if (a[0].y != b[0].y) return a[0].y < b[0].y;
    return a[0].x < b[0].x;
  });
  for (size_t i = 0; i + 1 < boxes.size(); i++) {
    for (int j = (int)i; j >= 0; j--) {
      if (std::abs(boxes[j + 1][0].y - boxes[j][0].y) < 10 && boxes[j + 1][0].x < boxes[j][0].x)
        std::swap(boxes[j], boxes[j + 1]);
      else
        break;
    }
  }
  return boxes;
}

// ---------------------------------------------------------------- recognition (CTC)
cv::Mat crop_box(const cv::Mat& img, const Quad& b) {
  int cw = (int)std::max(cv::norm(b[0] - b[1]), cv::norm(b[2] - b[3]));
  int ch = (int)std::max(cv::norm(b[0] - b[3]), cv::norm(b[1] - b[2]));
  cw = std::max(cw, 1);
  ch = std::max(ch, 1);
  cv::Point2f src[4] = {b[0], b[1], b[2], b[3]};
  cv::Point2f dst[4] = {{0.f, 0.f}, {(float)cw, 0.f}, {(float)cw, (float)ch}, {0.f, (float)ch}};
  cv::Mat M = cv::getPerspectiveTransform(src, dst);
  cv::Mat out;
  cv::warpPerspective(img, out, M, cv::Size(cw, ch), cv::INTER_CUBIC, cv::BORDER_REPLICATE);
  if ((float)out.rows / (float)out.cols >= 1.5f) cv::rotate(out, out, cv::ROTATE_90_COUNTERCLOCKWISE);
  return out;
}

void recognize(Engine& e, const std::vector<cv::Mat>& crops, std::vector<std::string>& texts,
               std::vector<float>& scores) {
  const size_t n = crops.size();
  texts.assign(n, std::string());
  scores.assign(n, 0.f);
  std::vector<int> order(n);
  std::iota(order.begin(), order.end(), 0);
  std::stable_sort(order.begin(), order.end(), [&](int a, int b) {
    return (float)crops[a].cols / crops[a].rows < (float)crops[b].cols / crops[b].rows;
  });

  const int H = e.rec_h;
  Ort::MemoryInfo mi = Ort::MemoryInfo::CreateCpu(OrtArenaAllocator, OrtMemTypeDefault);
  for (size_t b0 = 0; b0 < n; b0 += (size_t)e.rec_batch) {
    size_t m = std::min<size_t>((size_t)e.rec_batch, n - b0);
    float maxr = 320.0f / (float)H;
    for (size_t k = 0; k < m; k++) {
      const cv::Mat& c = crops[order[b0 + k]];
      maxr = std::max(maxr, (float)c.cols / (float)c.rows);
    }
    int W = std::max(16, std::min((int)(H * maxr), 3200));
    std::vector<float> buf((size_t)m * 3 * H * W, 0.0f);
    for (size_t k = 0; k < m; k++) {
      const cv::Mat& c = crops[order[b0 + k]];
      int rw = std::min(W, (int)std::ceil(H * (float)c.cols / (float)c.rows));
      rw = std::max(rw, 1);
      cv::Mat rz;
      cv::resize(c, rz, cv::Size(rw, H), 0, 0, cv::INTER_LINEAR);
      for (int y = 0; y < H; y++) {
        const unsigned char* row = rz.ptr<unsigned char>(y);
        for (int x = 0; x < rw; x++)
          for (int ch = 0; ch < 3; ch++)
            buf[((k * 3 + ch) * H + y) * (size_t)W + x] = (row[x * 3 + ch] / 255.0f - 0.5f) / 0.5f;
      }
    }
    std::array<int64_t, 4> shp{(int64_t)m, 3, H, W};
    Ort::Value t = Ort::Value::CreateTensor<float>(mi, buf.data(), buf.size(), shp.data(), shp.size());
    const char* inn[] = {e.rec_in.c_str()};
    const char* outn[] = {e.rec_out.c_str()};
    auto outs = e.rec->Run(Ort::RunOptions{nullptr}, inn, &t, 1, outn, 1);
    auto so = outs[0].GetTensorTypeAndShapeInfo().GetShape();
    if (so.size() != 3) throw std::runtime_error("unexpected recognition output rank");
    const int T = (int)so[1], C = (int)so[2];
    const float* o = outs[0].GetTensorData<float>();

    // probabilities or raw logits?
    double s0 = 0;
    for (int c = 0; c < C; c++) s0 += o[c];
    const bool probs = std::fabs(s0 - 1.0) < 0.02;

    for (size_t k = 0; k < m; k++) {
      std::string text;
      double sum = 0;
      int cnt = 0, prev = -1;
      for (int tt = 0; tt < T; tt++) {
        const float* row = o + ((size_t)k * T + tt) * C;
        int best = 0;
        float mxv = row[0];
        for (int c = 1; c < C; c++)
          if (row[c] > mxv) { mxv = row[c]; best = c; }
        float prob = mxv;
        if (!probs) {
          double z = 0;
          for (int c = 0; c < C; c++) z += std::exp((double)row[c] - (double)mxv);
          prob = (float)(1.0 / z);
        }
        if (best != 0 && best != prev && (size_t)best < e.chars.size()) {
          text += e.chars[best];
          sum += prob;
          cnt++;
        }
        prev = best;
      }
      texts[order[b0 + k]] = text;
      scores[order[b0 + k]] = cnt ? (float)(sum / cnt) : 0.f;
    }
  }
}

// ---------------------------------------------------------------- JSON
void json_str(std::string& out, const std::string& s) {
  out += '"';
  for (unsigned char ch : s) {
    switch (ch) {
      case '"': out += "\\\""; break;
      case '\\': out += "\\\\"; break;
      case '\n': out += "\\n"; break;
      case '\r': out += "\\r"; break;
      case '\t': out += "\\t"; break;
      default:
        if (ch < 0x20) {
          char tmp[8];
          snprintf(tmp, sizeof tmp, "\\u%04x", ch);
          out += tmp;
        } else {
          out += (char)ch;
        }
    }
  }
  out += '"';
}

std::string run_pipeline(Engine& e, const cv::Mat& bgr) {
  std::vector<Quad> boxes = detect(e, bgr);
  std::vector<cv::Mat> crops;
  crops.reserve(boxes.size());
  for (const Quad& q : boxes) crops.push_back(crop_box(bgr, q));
  std::vector<std::string> texts;
  std::vector<float> scores;
  if (!crops.empty()) recognize(e, crops, texts, scores);

  std::string js = "[";
  bool first = true;
  for (size_t i = 0; i < boxes.size(); i++) {
    if (texts[i].empty()) continue;
    if (!first) js += ",";
    first = false;
    js += "[[";
    for (int k = 0; k < 4; k++) {
      char tmp[64];
      snprintf(tmp, sizeof tmp, "%s[%d,%d]", k ? "," : "", (int)boxes[i][k].x, (int)boxes[i][k].y);
      js += tmp;
    }
    js += "],[";
    json_str(js, texts[i]);
    char sc[32];
    snprintf(sc, sizeof sc, ",%.4f]]", scores[i]);
    js += sc;
  }
  js += "]";
  return js;
}

}  // namespace

// ================================================================ C ABI
OCR_API int ocr_init(const char* det_model_path, const char* rec_model_path, const char* keys_path,
                     int num_threads) {
  std::lock_guard<std::mutex> lk(g_mu);
  try {
    g_err.clear();
    if (!det_model_path || !rec_model_path || !keys_path) { g_err = "null path"; return -1; }
    auto e = std::make_unique<Engine>();
    int th = std::max(1, std::min(num_threads <= 0 ? 4 : num_threads, 16));
    e->det = make_session(*e, det_model_path, th);
    e->rec = make_session(*e, rec_model_path, th);
    e->det_in = input_name(*e->det);
    e->det_out = output_name(*e->det);
    e->rec_in = input_name(*e->rec);
    e->rec_out = output_name(*e->rec);

    // character list: blank + dictionary lines (+ space if the model has one more class)
    FILE* f = open_read(keys_path);
    if (!f) { g_err = std::string("cannot open keys file: ") + keys_path; return -2; }
    std::string data;
    char tmp[65536];
    size_t got;
    while ((got = fread(tmp, 1, sizeof tmp, f)) > 0) data.append(tmp, got);
    fclose(f);
    if (data.size() >= 3 && (unsigned char)data[0] == 0xEF && (unsigned char)data[1] == 0xBB &&
        (unsigned char)data[2] == 0xBF)
      data.erase(0, 3);
    std::vector<std::string> keys;
    size_t pos = 0;
    while (pos < data.size()) {
      size_t nl = data.find('\n', pos);
      std::string line = data.substr(pos, nl == std::string::npos ? std::string::npos : nl - pos);
      while (!line.empty() && line.back() == '\r') line.pop_back();
      keys.push_back(line);
      if (nl == std::string::npos) break;
      pos = nl + 1;
    }
    if (keys.empty()) { g_err = "keys file is empty"; return -3; }

    long long classes = -1;
    {
      auto sh = e->rec->GetOutputTypeInfo(0).GetTensorTypeAndShapeInfo().GetShape();
      if (sh.size() == 3) classes = sh[2];
    }
    e->chars.clear();
    e->chars.push_back("");
    for (auto& k : keys) e->chars.push_back(k);
    if (classes > 0) {
      if ((long long)keys.size() + 2 == classes) e->chars.push_back(" ");
      else if ((long long)keys.size() + 1 != classes) {
        g_err = "dictionary has " + std::to_string(keys.size()) + " lines but the recognition model has " +
                std::to_string(classes) + " classes (wrong keys file for this model)";
        return -4;
      }
    } else {
      e->chars.push_back(" ");
    }
    g_eng = std::move(e);
    return 0;
  } catch (const std::exception& ex) {
    g_err = ex.what();
    g_eng.reset();
    return -9;
  } catch (...) {
    g_err = "unknown error in ocr_init";
    g_eng.reset();
    return -9;
  }
}

OCR_API int ocr_set_options(int det_limit_side, float det_thresh, float box_thresh, float unclip_ratio,
                            int rec_batch) {
  std::lock_guard<std::mutex> lk(g_mu);
  if (!g_eng) { g_err = "engine not initialised"; return -1; }
  if (det_limit_side >= 64) g_eng->det_limit = det_limit_side;
  if (det_thresh > 0.f) g_eng->det_thresh = det_thresh;
  if (box_thresh > 0.f) g_eng->box_thresh = box_thresh;
  if (unclip_ratio > 0.f) g_eng->unclip = unclip_ratio;
  if (rec_batch >= 1) g_eng->rec_batch = std::min(rec_batch, 32);
  return 0;
}

OCR_API char* ocr_run_rgb(const unsigned char* rgb, int width, int height) {
  std::lock_guard<std::mutex> lk(g_mu);
  try {
    g_err.clear();
    if (!g_eng) { g_err = "engine not initialised"; return nullptr; }
    if (!rgb || width < 1 || height < 1) { g_err = "bad image buffer"; return nullptr; }
    cv::Mat src(height, width, CV_8UC3, (void*)rgb);
    cv::Mat bgr;
    cv::cvtColor(src, bgr, cv::COLOR_RGB2BGR);
    return dup_str(run_pipeline(*g_eng, bgr));
  } catch (const std::exception& ex) {
    g_err = ex.what();
    return nullptr;
  } catch (...) {
    g_err = "unknown error in ocr_run_rgb";
    return nullptr;
  }
}

OCR_API char* ocr_run_image(const char* image_path) {
  std::lock_guard<std::mutex> lk(g_mu);
  try {
    g_err.clear();
    if (!g_eng) { g_err = "engine not initialised"; return nullptr; }
    if (!image_path) { g_err = "null image path"; return nullptr; }
    std::vector<unsigned char> bytes;
    if (!read_file(image_path, bytes)) { g_err = std::string("cannot read image: ") + image_path; return nullptr; }
    int w = 0, h = 0, comp = 0;
    unsigned char* px = stbi_load_from_memory(bytes.data(), (int)bytes.size(), &w, &h, &comp, 3);
    if (!px) {
      g_err = std::string("cannot decode image (PNG/JPG/BMP only): ") + image_path;
      return nullptr;
    }
    cv::Mat src(h, w, CV_8UC3, px);
    cv::Mat bgr;
    cv::cvtColor(src, bgr, cv::COLOR_RGB2BGR);
    stbi_image_free(px);
    return dup_str(run_pipeline(*g_eng, bgr));
  } catch (const std::exception& ex) {
    g_err = ex.what();
    return nullptr;
  } catch (...) {
    g_err = "unknown error in ocr_run_image";
    return nullptr;
  }
}

OCR_API const char* ocr_last_error() { return g_err.c_str(); }

OCR_API void ocr_free_string(char* ptr) { free(ptr); }

OCR_API void ocr_shutdown() {
  std::lock_guard<std::mutex> lk(g_mu);
  g_eng.reset();
}
