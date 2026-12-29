"""Mandatory native detector entry points and dependencies for freezing."""
from PIL import Image, ImageOps
from _red_workers import (find_candidate_clusters, image_hash, verify_cluster, phash64,
                          pixel_signature, signature_metrics, signatures_match)
