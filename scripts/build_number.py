"""从 Git 跟踪的 .build-number 续号，成功生成固件后再更新文件。"""
from pathlib import Path

from platformio.package.lockfile import LockFile

Import("env")

counter = Path(env.subst("$PROJECT_DIR")) / ".build-number"
version = env.GetProjectOption("custom_firmware_version")


def last_build():
    if not counter.exists():
        return 0
    value = counter.read_text(encoding="ascii").strip()
    if not value.isdecimal():
        raise ValueError(f"Invalid build number in {counter}")
    return int(value)


def versioned_main(project_env, node):
    # PlatformIO 可能传入绝对路径，Arduino 框架也有一个 main.cpp。
    if Path(node.srcnode().get_abspath()) != Path(env.subst("$PROJECT_SRC_DIR")) / "main.cpp":
        return node
    number = last_build() + 1
    env["LS_BUILD_NUMBER"] = number
    # 每次仅让 main.cpp 的编译参数发生变化，复用框架、依赖库和其他源文件的缓存。
    return project_env.Object(node, CPPDEFINES=[
        *project_env["CPPDEFINES"],
        ("LS_VERSION", project_env.StringifyMacro(version)),
        ("LS_BUILD", project_env.StringifyMacro(str(number))),
    ])


def record_build(source, target, env):
    # 只有 .bin 生成成功才记账。刷新编辑器索引或编译失败不会消耗编号。
    number = env["LS_BUILD_NUMBER"]
    with LockFile(str(counter)):
        if last_build() != number - 1:
            raise RuntimeError("Another build finished first. Run Build again.")
        temporary = counter.with_suffix(".tmp")
        temporary.write_text(f"{number}\n", encoding="ascii")
        temporary.replace(counter)
    print(f"LocalSend v{version} Build {number}")


# pre 阶段设置编译参数。等 post 阶段平台创建好 .bin 的构建规则再绑定回调，
# 避免增量编译时旧文件上的回调被新的构建规则替换。
if "LS_BUILD_NUMBER" in env:
    env.AddPostAction("$BUILD_DIR/${PROGNAME}.bin", record_build)
else:
    env.AddBuildMiddleware(versioned_main, "*main.cpp")
