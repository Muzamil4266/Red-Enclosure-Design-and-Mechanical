"""Required native scanner API. Imports also expose dependencies to the bundler."""
from PIL import Image, ImageOps, ImageEnhance, ImageFilter, ImageDraw
from _red_extras import (
    MAX_PHOTOS, IMAGE_TYPES, PREVIEW_MAX, START_FULL, THUMB, FINAL_MAX_SIDE, DET_MAX_SIDE,
    FULL_QUAD, FILTERS, DEFAULT_FILTER, GRAY_FILTERS, SHARPEN_LEVELS, DEFAULT_SHARPEN,
    load_oriented, order_quad, is_full_quad, crop_to_quad, enhance, _shade_fix, _color_filter,
    apply_filter, process_page, build_scanned, draw_crop_overlay)

# Expose dynamic C++ dependencies to frozen application builders.
import sys
if getattr(sys, "frozen", False):
    import cv2
    import numpy
