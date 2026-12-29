"""Application paths and mapping interface for the required native component store."""
import os
from collections.abc import MutableMapping
import app_paths
from PIL import Image
import sqlite3, ast, hashlib, pathlib, threading, base64, json, io, re
from _red_extras import NativeStore, _base_name, _image_info, _sha, _to_bytes

BASE_DIR = os.path.dirname(os.path.abspath(__file__))
DB_FILE = app_paths.user_path("components.db")

class _MappingType(type(NativeStore), type(MutableMapping)):
    pass

class ComponentStore(NativeStore, MutableMapping, metaclass=_MappingType):
    def __init__(self, path=DB_FILE):
        super().__init__(path, BASE_DIR)

EMBEDDED_COMPONENTS = ComponentStore()
