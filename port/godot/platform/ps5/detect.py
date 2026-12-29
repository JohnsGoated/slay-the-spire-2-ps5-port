# Godot platform for a PS5 home screen app: Vulkan (RADV from PS5_Vulkan, linked in), .NET linked in, no dynamic libraries.
import os


def get_name():
    return "PS5"


def can_build():
    return os.path.exists("/root/sts2/bin/ps5cc")


def get_tools(env):
    return ["cc", "c++", "ar", "link", "textfile", "zip"]


def get_opts():
    return []


def get_doc_classes():
    return []


def get_doc_path():
    return "doc_classes"


def get_flags():
    return {"arch": "x86_64", "target": "template_release", "supported": ["mono"]}


def configure(env):
    env["CC"] = "/root/sts2/bin/ps5cc"
    env["CXX"] = "/root/sts2/bin/ps5cc"
    env["LINK"] = "/root/sts2/bin/ps5collect"  # only notes what would be linked; build/app.sh links
    env["AR"] = "/usr/lib/llvm-18/bin/llvm-ar"
    env["RANLIB"] = "/usr/lib/llvm-18/bin/llvm-ranlib"
    env["use_llvm"] = True
    env.Append(CCFLAGS=["-fPIC", "-march=znver2", "-ffunction-sections", "-fdata-sections"])
    env.Append(CXXFLAGS=["-frtti"])  # off by default for this target
    env.Prepend(CPPPATH=["#platform/ps5"])
    env.Append(CPPDEFINES=["UNIX_ENABLED", "PS5_ENABLED", "NO_FCNTL", ("_GNU_SOURCE", 1), "VULKAN_ENABLED", "RD_ENABLED"])
    env["builtin_pcre2_with_jit"] = False
