import os
import os.path as osp
from os import path


def via_os():
    return os.path.join("a", "b")


def via_alias():
    return osp.join("a", "b")


def via_from():
    return path.join("a", "b")
