"""M13协议、自动上报、告警和睡眠命令冒烟测试：只用标准库。"""

import math
import struct
import zlib

FRAME_HEAD = 0xA5B6
FRAME_TAIL = 0xB6A5
PROTOCOL_VERSION = 0x02
FIRMWARE_MAGIC = b"\x5A\xA5\xC3\x3C"
APP2_MAX_SIZE = 128 * 1024
APP1_START = 0x08011000

PT100_VOLT_TO_RESISTANCE_K = 542.368
PT100_VOLT_TO_RESISTANCE_B = 0.361
PT100_R0 = 100.0
PT100_A = 3.9083e-3
PT100_B = -5.775e-7


def pt100_voltage_to_resistance(voltage: float) -> float:
    """与固件使用相同的平台标定关系，便于电脑端检查关键已知点。"""
    return PT100_VOLT_TO_RESISTANCE_K * voltage + PT100_VOLT_TO_RESISTANCE_B


def pt100_resistance_to_temperature(resistance: float) -> float:
    ratio = resistance / PT100_R0
    discriminant = PT100_A * PT100_A - 4.0 * PT100_B * (1.0 - ratio)
    return (-PT100_A + math.sqrt(discriminant)) / (2.0 * PT100_B)


def crc16_modbus(data: bytes) -> int:
    crc = 0xFFFF
    for value in data:
        crc ^= value
        for _ in range(8):
            crc = ((crc >> 1) ^ 0xA001) if (crc & 1) else (crc >> 1)
    return crc


def build_frame(device_id: int, frame_type: int, command: int,
                payload: bytes = b"") -> str:
    """先构造二进制帧，再编码成线上发送的大写ASCII十六进制。"""
    raw = bytearray()
    raw += FRAME_HEAD.to_bytes(2, "big")
    raw += device_id.to_bytes(2, "big")
    raw.append(frame_type)
    raw += command.to_bytes(2, "big")
    raw.append(len(payload))
    raw.append(PROTOCOL_VERSION)
    raw += payload
    raw += crc16_modbus(raw).to_bytes(2, "big")
    raw += FRAME_TAIL.to_bytes(2, "big")
    return raw.hex().upper()


def parse_frame(ascii_frame: str) -> dict:
    """按M04接收顺序检查长度、帧头帧尾、版本和CRC。"""
    if len(ascii_frame) % 2:
        raise ValueError("ASCII长度必须为偶数")
    raw = bytes.fromhex(ascii_frame)
    if len(raw) < 13:
        raise ValueError("二进制帧不足13字节")
    if int.from_bytes(raw[0:2], "big") != FRAME_HEAD:
        raise ValueError("帧头错误")
    if int.from_bytes(raw[-2:], "big") != FRAME_TAIL:
        raise ValueError("帧尾错误")

    payload_length = raw[7]
    if len(raw) != 13 + payload_length:
        raise ValueError("payload长度与总长度不一致")
    if raw[8] != PROTOCOL_VERSION:
        raise ValueError("协议版本错误")

    crc_received = int.from_bytes(raw[9 + payload_length:11 + payload_length],
                                  "big")
    crc_calculated = crc16_modbus(raw[:9 + payload_length])
    if crc_received != crc_calculated:
        raise ValueError("CRC错误")

    return {
        "id": int.from_bytes(raw[2:4], "big"),
        "type": raw[4],
        "command": int.from_bytes(raw[5:7], "big"),
        "payload": raw[9:9 + payload_length],
    }


def expect_error(ascii_frame: str, expected_text: str) -> None:
    try:
        parse_frame(ascii_frame)
    except ValueError as error:
        assert expected_text in str(error)
        return
    raise AssertionError("此测试帧本应被拒绝")


def alarm_rising_edge(previous_over: bool, current_over: bool) -> bool:
    """与固件相同：只有未超限变为超限时生成一次事件。"""
    return current_over and not previous_over


def push_recent(records: list[str], record: str) -> list[str]:
    """新记录放最前，只保留最近10条。"""
    return [record] + records[:9]


def stage_firmware_to_app2(firmware_stream: bytes) -> bytes:
    """模拟M15：校验传输魔术字，并去掉前4字节后得到APP2镜像。"""
    if len(firmware_stream) < 12:
        raise ValueError("固件至少包含4字节魔术字和8字节向量表")
    if firmware_stream[:4] != FIRMWARE_MAGIC:
        raise ValueError("固件魔术字错误")
    app_image = firmware_stream[4:]
    if len(app_image) > APP2_MAX_SIZE:
        raise ValueError("固件超过APP2容量")
    return app_image


def validate_app2_image(app_image: bytes, expected_crc32: int) -> bool:
    """模拟M16擦APP1前的大小、CRC32和APP1链接向量检查。"""
    if len(app_image) < 8 or len(app_image) > APP2_MAX_SIZE:
        return False
    if zlib.crc32(app_image) != expected_crc32:
        return False

    app_msp = int.from_bytes(app_image[0:4], "little")
    reset_handler = int.from_bytes(app_image[4:8], "little")
    reset_address = reset_handler & ~1
    return (0x20000000 <= app_msp <= 0x20020000 and
            app_msp % 8 == 0 and
            reset_handler & 1 == 1 and
            APP1_START <= reset_address < APP1_START + len(app_image))


def main() -> None:
    broadcast = "A5B6FFFF05FFFF00021C10B6A5"
    heartbeat = "A5B60001058888000263A1B6A5"
    reboot = "A5B60001010101000215ABB6A5"

    assert parse_frame(broadcast)["id"] == 0xFFFF
    assert build_frame(0x0001, 0x05, 0x8888) == heartbeat
    assert build_frame(0x0001, 0x01, 0x0101) == reboot

    # 把重启帧中的一个数据字符改掉但保留旧CRC，必须检测出错误。
    broken_crc = reboot[:10] + "F" + reboot[11:]
    expect_error(broken_crc, "CRC错误")
    expect_error(reboot[:-1], "ASCII长度必须为偶数")

    # M05系统管理命令的预期应答。
    reboot_ok = build_frame(0x0001, 0x02, 0x0101, b"\xFF")
    version = build_frame(0x0001, 0x02, 0x0104, b"\x02\x00\x01\x00")
    device_id = build_frame(0x0001, 0x02, 0x0111, b"\x00\x01")
    baud_code = build_frame(0x0001, 0x02, 0x0112, b"\x13")

    assert parse_frame(reboot_ok)["payload"] == b"\xFF"
    assert parse_frame(version)["payload"] == b"\x02\x00\x01\x00"
    assert parse_frame(device_id)["payload"] == b"\x00\x01"
    assert parse_frame(baud_code)["payload"] == b"\x13"

    # M06时间命令统一使用4字节大端UTC秒。
    sample_utc = 1767225600  # 2026-01-01 00:00:00 UTC
    utc_payload = sample_utc.to_bytes(4, "big")
    set_utc = build_frame(0x0001, 0x01, 0x0105, utc_payload)
    set_utc_ok = build_frame(0x0001, 0x02, 0x0105, b"\xFF")
    get_utc = build_frame(0x0001, 0x01, 0x0106)
    utc_response = build_frame(0x0001, 0x02, 0x0106, utc_payload)

    assert parse_frame(set_utc)["payload"] == utc_payload
    assert parse_frame(set_utc_ok)["payload"] == b"\xFF"
    assert parse_frame(get_utc)["payload"] == b""
    assert int.from_bytes(parse_frame(utc_response)["payload"], "big") == sample_utc

    # M07：查询CH0/CH1不带参数，返回4字节大端IEEE-754浮点数。
    get_ch0 = build_frame(0x0001, 0x01, 0x0201)
    get_ch1 = build_frame(0x0001, 0x01, 0x0202)
    set_dac = build_frame(0x0001, 0x01, 0x0301, b"\x08\x00")
    ch0_response = build_frame(0x0001, 0x02, 0x0201, struct.pack(">f", 1.65))
    ch1_response = build_frame(0x0001, 0x02, 0x0202, struct.pack(">f", 1.65))
    set_dac_ok = build_frame(0x0001, 0x02, 0x0301, b"\xFF")

    assert parse_frame(get_ch0)["payload"] == b""
    assert parse_frame(get_ch1)["payload"] == b""
    assert parse_frame(set_dac)["payload"] == b"\x08\x00"
    assert abs(struct.unpack(">f", parse_frame(ch0_response)["payload"])[0] - 1.65) < 0.001
    assert abs(struct.unpack(">f", parse_frame(ch1_response)["payload"])[0] - 1.65) < 0.001
    assert parse_frame(set_dac_ok)["payload"] == b"\xFF"

    # M08：0221查询CH2/PT100，回复4字节大端float摄氏温度。
    get_ch2 = build_frame(0x0001, 0x01, 0x0221)
    ch2_response = build_frame(0x0001, 0x02, 0x0221,
                               struct.pack(">f", 25.0))
    assert parse_frame(get_ch2)["payload"] == b""
    assert abs(struct.unpack(">f", parse_frame(ch2_response)["payload"])[0] - 25.0) < 0.001

    # 已知100欧姆约为0摄氏度，并检查电阻增大时温度单调上升。
    voltage_at_100_ohm = ((100.0 - PT100_VOLT_TO_RESISTANCE_B) /
                          PT100_VOLT_TO_RESISTANCE_K)
    resistance = pt100_voltage_to_resistance(voltage_at_100_ohm)
    temperature_0c = pt100_resistance_to_temperature(resistance)
    temperature_high = pt100_resistance_to_temperature(138.505)
    assert abs(resistance - 100.0) < 0.001
    assert abs(temperature_0c) < 0.01
    assert temperature_high > temperature_0c

    # M10：设备参数、变比、上报间隔和阈值命令。
    # float统一按大端IEEE-754打包，与固件payload_get/put_float_be对应。
    set_device_id = build_frame(0x0001, 0x01, 0x01A1,
                                b"\x00\x02")
    set_device_id_ok = build_frame(0x0002, 0x02, 0x01A1,
                                   b"\xFF")
    set_baud = build_frame(0x0002, 0x01, 0x01A2, b"\x14")
    set_baud_ok = build_frame(0x0002, 0x02, 0x01A2, b"\xFF")
    set_ch0_ratio = build_frame(0x0002, 0x01, 0x0241,
                                struct.pack(">f", 2.0))
    set_ch1_ratio = build_frame(0x0002, 0x01, 0x0242,
                                struct.pack(">f", 0.5))
    set_interval = build_frame(0x0002, 0x01, 0x0261, b"\x02")

    get_thresholds = build_frame(0x0002, 0x01, 0x0400)
    thresholds_reply = build_frame(
        0x0002, 0x02, 0x0400,
        struct.pack(">f", 12.5) + struct.pack(">f", 23.5),
    )
    get_ch2_threshold = build_frame(0x0002, 0x01, 0x0403)
    set_ch0_threshold = build_frame(0x0002, 0x01, 0x0411,
                                    struct.pack(">f", 12.5))
    set_ch1_threshold = build_frame(0x0002, 0x01, 0x0412,
                                    struct.pack(">f", 23.5))
    set_ch2_threshold = build_frame(0x0002, 0x01, 0x0413,
                                    struct.pack(">f", 80.0))
    parameter_ok = build_frame(0x0002, 0x02, 0x0413, b"\xFF")

    assert parse_frame(set_device_id)["payload"] == b"\x00\x02"
    assert parse_frame(set_device_id_ok)["id"] == 0x0002
    assert parse_frame(set_baud)["payload"] == b"\x14"
    assert parse_frame(set_baud_ok)["payload"] == b"\xFF"
    assert struct.unpack(">f", parse_frame(set_ch0_ratio)["payload"])[0] == 2.0
    assert struct.unpack(">f", parse_frame(set_ch1_ratio)["payload"])[0] == 0.5
    assert parse_frame(set_interval)["payload"] == b"\x02"
    assert parse_frame(get_thresholds)["payload"] == b""
    threshold_payload = parse_frame(thresholds_reply)["payload"]
    assert struct.unpack(">f", threshold_payload[0:4])[0] == 12.5
    assert struct.unpack(">f", threshold_payload[4:8])[0] == 23.5
    assert parse_frame(get_ch2_threshold)["payload"] == b""
    assert struct.unpack(">f", parse_frame(set_ch0_threshold)["payload"])[0] == 12.5
    assert struct.unpack(">f", parse_frame(set_ch1_threshold)["payload"])[0] == 23.5
    assert struct.unpack(">f", parse_frame(set_ch2_threshold)["payload"])[0] == 80.0
    assert parse_frame(parameter_ok)["payload"] == b"\xFF"

    # M11：0302无payload启动，自动上报固定携带UTC、CH0、CH1共12字节。
    start_auto = build_frame(0x0001, 0x01, 0x0302)
    auto_payload = (sample_utc.to_bytes(4, "big") +
                    struct.pack(">f", 1.25) +
                    struct.pack(">f", 2.5))
    auto_report = build_frame(0x0001, 0x02, 0x0302, auto_payload)
    stop_auto = build_frame(0x0001, 0x01, 0x0303)
    stop_auto_ok = build_frame(0x0001, 0x02, 0x0303, b"\xFF")

    assert parse_frame(start_auto)["payload"] == b""
    report_payload = parse_frame(auto_report)["payload"]
    assert len(report_payload) == 12
    assert int.from_bytes(report_payload[0:4], "big") == sample_utc
    assert struct.unpack(">f", report_payload[4:8])[0] == 1.25
    assert struct.unpack(">f", report_payload[8:12])[0] == 2.5
    assert parse_frame(stop_auto)["payload"] == b""
    assert parse_frame(stop_auto_ok)["payload"] == b"\xFF"

    # M12：告警模式是1字节；查询和清除命令本身不携带payload。
    set_alarm_active = build_frame(0x0001, 0x01, 0x0601, b"\x01")
    set_alarm_active_ok = build_frame(0x0001, 0x02, 0x0601, b"\xFF")
    set_alarm_passive = build_frame(0x0001, 0x01, 0x0601, b"\x02")
    get_alarm_records = build_frame(0x0001, 0x01, 0x0602)
    clear_alarm_records = build_frame(0x0001, 0x01, 0x0603)
    clear_alarm_ok = build_frame(0x0001, 0x02, 0x0603, b"\xFF")

    assert parse_frame(set_alarm_active)["payload"] == b"\x01"
    assert parse_frame(set_alarm_active_ok)["payload"] == b"\xFF"
    assert parse_frame(set_alarm_passive)["payload"] == b"\x02"
    assert parse_frame(get_alarm_records)["payload"] == b""
    assert parse_frame(clear_alarm_records)["payload"] == b""
    assert parse_frame(clear_alarm_ok)["payload"] == b"\xFF"

    # M13：03AA不带payload；设备先回复FF，约10秒后另发纯文本提示。
    enter_deep_sleep = build_frame(0x0001, 0x01, 0x03AA)
    enter_deep_sleep_ok = build_frame(0x0001, 0x02, 0x03AA, b"\xFF")
    wakeup_text = b"instrument wakeup\r\n"

    assert parse_frame(enter_deep_sleep)["payload"] == b""
    assert parse_frame(enter_deep_sleep_ok)["payload"] == b"\xFF"
    assert wakeup_text.decode("ascii").strip() == "instrument wakeup"

    # M14：0501让APP记录升级意图并复位；0502是Bootloader等待的无Payload命令。
    enter_bootloader = build_frame(0x0001, 0x01, 0x0501)
    enter_bootloader_ok = build_frame(0x0001, 0x02, 0x0501, b"\xFF")
    prepare_firmware = build_frame(0x0001, 0x01, 0x0502)

    assert parse_frame(enter_bootloader)["payload"] == b""
    assert parse_frame(enter_bootloader_ok)["payload"] == b"\xFF"
    assert parse_frame(prepare_firmware)["payload"] == b""

    # M15：0502通过后接收裸bin；TEMP保留魔术字，APP2只保存真正APP镜像。
    fake_app = b"\x00\x10\x02\x20\x01\x11\x01\x08" + bytes(range(32))
    firmware_stream = FIRMWARE_MAGIC + fake_app
    assert stage_firmware_to_app2(firmware_stream) == fake_app

    try:
        stage_firmware_to_app2(b"BAD!" + fake_app)
        raise AssertionError("错误魔术字必须被拒绝")
    except ValueError as error:
        assert "魔术字" in str(error)

    try:
        stage_firmware_to_app2(FIRMWARE_MAGIC + bytes(APP2_MAX_SIZE + 1))
        raise AssertionError("超出APP2容量的固件必须被拒绝")
    except ValueError as error:
        assert "超过APP2容量" in str(error)

    prepare_ok = build_frame(0x0001, 0x02, 0x0502, b"\xFF")
    prepare_error = build_frame(0x0001, 0xFF, 0x0502)
    assert parse_frame(prepare_ok)["payload"] == b"\xFF"
    assert parse_frame(prepare_error)["type"] == 0xFF

    # M16：0503仍是普通CIMC帧；真正擦APP1前再次验证APP2内容。
    install_firmware = build_frame(0x0001, 0x01, 0x0503)
    install_ok = build_frame(0x0001, 0x02, 0x0503, b"\xFF")
    install_error = build_frame(0x0001, 0xFF, 0x0503)
    valid_app = b"\x00\x10\x00\x20\x09\x10\x01\x08" + bytes(range(32))
    valid_crc32 = zlib.crc32(valid_app)

    assert parse_frame(install_firmware)["payload"] == b""
    assert parse_frame(install_ok)["payload"] == b"\xFF"
    assert parse_frame(install_error)["type"] == 0xFF
    assert validate_app2_image(valid_app, valid_crc32)
    assert not validate_app2_image(valid_app, valid_crc32 ^ 1)
    assert not validate_app2_image(
        b"\x00\x10\x00\x20\x01\x00\x00\x08" + bytes(range(32)),
        zlib.crc32(b"\x00\x10\x00\x20\x01\x00\x00\x08" + bytes(range(32))),
    )

    # 持续超限只触发一次；恢复正常后再次超限才产生第二次上升沿。
    states = [False, True, True, True, False, True]
    event_count = 0
    previous = False
    for current in states:
        event_count += int(alarm_rising_edge(previous, current))
        previous = current
    assert event_count == 2

    # 清除时若信号仍超限，就把当前状态作为previous，不会立即重建记录。
    previous = True
    assert not alarm_rising_edge(previous, True)
    previous = False
    assert alarm_rising_edge(previous, True)

    records: list[str] = []
    for index in range(12):
        records = push_recent(records, f"alarm-{index}")
    assert len(records) == 10
    assert records[0] == "alarm-11"
    assert records[-1] == "alarm-2"

    print("M16 APP2-to-APP1 install smoke test: passed")
    print("heartbeat :", heartbeat)
    print("reboot OK :", reboot_ok)
    print("version   :", version)
    print("device ID :", device_id)
    print("baud code :", baud_code)
    print("set UTC   :", set_utc)
    print("get UTC   :", get_utc)
    print("UTC reply :", utc_response)
    print("get CH0   :", get_ch0)
    print("get CH1   :", get_ch1)
    print("set DAC   :", set_dac)
    print("DAC OK    :", set_dac_ok)
    print("get CH2   :", get_ch2)
    print("CH2 25C   :", ch2_response)
    print("set ID    :", set_device_id)
    print("new ID OK :", set_device_id_ok)
    print("set baud  :", set_baud)
    print("baud OK   :", set_baud_ok)
    print("set ratio0:", set_ch0_ratio)
    print("set ratio1:", set_ch1_ratio)
    print("interval  :", set_interval)
    print("get limits:", get_thresholds)
    print("limits    :", thresholds_reply)
    print("set limit0:", set_ch0_threshold)
    print("set limit1:", set_ch1_threshold)
    print("set limit2:", set_ch2_threshold)
    print("start auto:", start_auto)
    print("auto data :", auto_report)
    print("stop auto :", stop_auto)
    print("stop OK   :", stop_auto_ok)
    print("alarm on  :", set_alarm_active)
    print("alarm off :", set_alarm_passive)
    print("get alarm :", get_alarm_records)
    print("clear     :", clear_alarm_records)
    print("clear OK  :", clear_alarm_ok)
    print("deep sleep:", enter_deep_sleep)
    print("sleep OK  :", enter_deep_sleep_ok)
    print("wake text :", wakeup_text.decode("ascii").strip())
    print("enter boot:", enter_bootloader)
    print("boot OK   :", enter_bootloader_ok)
    print("prepare FW:", prepare_firmware)
    print("prepare OK:", prepare_ok)
    print("prepare ER:", prepare_error)
    print("install FW:", install_firmware)
    print("install OK:", install_ok)
    print("install ER:", install_error)


if __name__ == "__main__":
    main()
