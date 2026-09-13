"""M17发布前静态预检：只检查可由电脑自动确认的工程一致性。"""

from pathlib import Path
import re
import subprocess
import sys
import xml.etree.ElementTree as ET


PROJECT_ROOT = Path(__file__).resolve().parents[1]
APP_ROOT = PROJECT_ROOT / "APP"
BOOT_ROOT = PROJECT_ROOT / "Bootloader"


def require(condition: bool, message: str) -> None:
    """条件不满足就立即停止，避免带着错误工程继续烧录。"""
    if not condition:
        raise AssertionError(message)


def check_keil_project(project_file: Path,
                       expected_address: str,
                       expected_scatter: str) -> int:
    """检查Keil工程引用文件、下载地址和链接文件是否一致。"""
    tree = ET.parse(project_file)
    root = tree.getroot()
    project_dir = project_file.parent

    text_address = root.findtext(".//TextAddressRange", "").lower()
    scatter_file = root.findtext(".//ScatterFile", "").replace("\\", "/")
    require(text_address == expected_address.lower(),
            f"{project_file.name} 下载地址错误：{text_address}")
    require(scatter_file.lower().endswith(expected_scatter.lower()),
            f"{project_file.name} 链接文件错误：{scatter_file}")

    missing = []
    file_paths = root.findall(".//FilePath")
    for element in file_paths:
        if not element.text:
            continue
        relative = element.text.replace("\\", "/")
        candidate = (project_dir / relative).resolve()
        if not candidate.exists():
            missing.append(relative)
    require(not missing,
            f"{project_file.name} 存在缺失文件：{', '.join(missing)}")
    return len(file_paths)


def check_scatter(scatter_file: Path,
                  expected_address: int,
                  expected_size: int) -> None:
    """检查真正决定链接位置的Scatter文件，避免APP覆盖Bootloader。"""
    text = scatter_file.read_text(encoding="utf-8")
    match = re.search(
        r"LR_IROM1\s+(0x[0-9A-Fa-f]+)\s+(0x[0-9A-Fa-f]+)", text)
    require(match is not None, f"无法读取{scatter_file.name}的Flash布局")
    address = int(match.group(1), 16)
    size = int(match.group(2), 16)
    require(address == expected_address and size == expected_size,
            f"{scatter_file.name}布局错误：0x{address:08X}/0x{size:X}")
    require("gd32f4xx_fmc.o (+RO)" in text,
            f"{scatter_file.name}未将Flash擦写代码安排到RAM")


def check_shared_partition() -> None:
    """APP和Bootloader必须使用同一份分区定义。"""
    app_partition = (APP_ROOT / "common/bl_partition.h").read_bytes()
    boot_partition = (BOOT_ROOT / "common/bl_partition.h").read_bytes()
    require(app_partition == boot_partition,
            "APP与Bootloader的bl_partition.h不一致")


def check_command_coverage() -> int:
    """确认题目要求的APP命令都已进入业务分发表。"""
    source = (APP_ROOT / "Function/cimc_command.c").read_text(encoding="utf-8")
    required_cases = [
        "CIMC_CMD_REBOOT", "CIMC_CMD_GET_FIRMWARE_VERSION",
        "CIMC_CMD_SET_UTC", "CIMC_CMD_GET_UTC",
        "CIMC_CMD_GET_DEVICE_ID", "CIMC_CMD_GET_BAUD_CODE",
        "CIMC_CMD_SET_DEVICE_ID", "CIMC_CMD_SET_BAUD_CODE",
        "CIMC_CMD_GET_CH0", "CIMC_CMD_GET_CH1", "CIMC_CMD_GET_CH2",
        "CIMC_CMD_SET_CH0_RATIO", "CIMC_CMD_SET_CH1_RATIO",
        "CIMC_CMD_SET_REPORT_INTERVAL", "CIMC_CMD_SET_DAC",
        "CIMC_CMD_START_AUTO_REPORT", "CIMC_CMD_STOP_AUTO_REPORT",
        "CIMC_CMD_ENTER_DEEP_SLEEP", "CIMC_CMD_ENTER_BOOTLOADER",
        "CIMC_CMD_GET_THRESHOLDS", "CIMC_CMD_GET_CH0_THRESHOLD",
        "CIMC_CMD_GET_CH1_THRESHOLD", "CIMC_CMD_GET_CH2_THRESHOLD",
        "CIMC_CMD_SET_CH0_THRESHOLD", "CIMC_CMD_SET_CH1_THRESHOLD",
        "CIMC_CMD_SET_CH2_THRESHOLD", "CIMC_CMD_SET_ALARM_MODE",
        "CIMC_CMD_GET_ALARM_RECORDS", "CIMC_CMD_CLEAR_ALARM_RECORDS",
    ]
    missing = [name for name in required_cases if f"case {name}:" not in source]
    require(not missing, f"APP命令分发缺失：{', '.join(missing)}")
    return len(required_cases)


def check_upgrade_chain() -> None:
    """确认Bootloader的准备、接收、安装三段升级链路仍存在。"""
    function_source = (BOOT_ROOT / "Function/Function.c").read_text(
        encoding="utf-8")
    protocol_source = (BOOT_ROOT / "Protocol/bl_protocol.c").read_text(
        encoding="utf-8")
    upgrade_source = (BOOT_ROOT / "Function/bl_upgrade.c").read_text(
        encoding="utf-8")
    required_tokens = {
        "Function.c": ["bl_upgrade_receive_to_app2", "bl_upgrade_install_app2"],
        "bl_protocol.c": ["BL_PROTOCOL_PREPARE_COMMAND",
                          "BL_PROTOCOL_INSTALL_COMMAND"],
        "bl_upgrade.c": ["bl_upgrade_validate_app2", "bl_flash_copy"],
    }
    sources = {
        "Function.c": function_source,
        "bl_protocol.c": protocol_source,
        "bl_upgrade.c": upgrade_source,
    }
    for name, tokens in required_tokens.items():
        missing = [token for token in tokens if token not in sources[name]]
        require(not missing, f"{name}升级链路缺失：{', '.join(missing)}")


def run_protocol_smoke_test() -> None:
    """复用M04～M16协议测试，防止最后整理时引入回归。"""
    script = PROJECT_ROOT / "Tools/protocol_smoke_test.py"
    result = subprocess.run(
        [sys.executable, str(script)],
        capture_output=True,
        text=True,
        encoding="utf-8",
        errors="replace",
        check=False,
    )
    require(result.returncode == 0,
            "协议冒烟测试失败：\n" + result.stdout + result.stderr)


def main() -> None:
    app_project = APP_ROOT / "project/CIMC_GD32_Template.uvprojx"
    boot_project = BOOT_ROOT / "project/CIMC_GD32_Template.uvprojx"

    app_files = check_keil_project(app_project, "0x08011000", "App_F470.sct")
    boot_files = check_keil_project(
        boot_project, "0x08000000", "BootLoader_F470.sct")
    check_scatter(APP_ROOT / "project/App_F470.sct", 0x08011000, 0x20000)
    check_scatter(
        BOOT_ROOT / "project/BootLoader_F470.sct", 0x08000000, 0x10000)
    check_shared_partition()
    command_count = check_command_coverage()
    check_upgrade_chain()
    run_protocol_smoke_test()

    print("M17 preflight: passed")
    print(f"Keil file references: APP={app_files}, Bootloader={boot_files}")
    print(f"APP command cases: {command_count}")
    print("Flash layout: Bootloader=0x08000000/64KiB, APP1=0x08011000/128KiB")
    print("Shared partition header: identical")
    print("Protocol smoke test: passed")
    print("Hardware regression: pending (must be verified on the board)")


if __name__ == "__main__":
    main()
