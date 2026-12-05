Import("env")

from pathlib import Path


framework_dir = Path(env.subst("$PROJECT_PACKAGES_DIR")) / "framework-arduinoespressif32"
rmt_hal = framework_dir / "cores" / "esp32" / "esp32-hal-rmt.c"

text = rmt_hal.read_text(encoding="utf-8")
old = "  rmt_receive_config_t receive_config;\n"
new = "  rmt_receive_config_t receive_config = {};\n"

if old in text:
    rmt_hal.write_text(text.replace(old, new, 1), encoding="utf-8")
