"""Generate embedded UI asset C/C++ tables for spacemarine-nx."""
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SRC_INSTALLER_PNG = ROOT / "app" / "assets_ui" / "installer.png"
SRC_STARTUP_PNG = ROOT / "app" / "assets_ui" / "startup.png"
OUT_DIR = ROOT / "app" / "generated"
OUT_H = OUT_DIR / "sm_embedded_assets.h"
OUT_CPP = OUT_DIR / "sm_embedded_assets.cpp"


def emit_asset(lines: list[str], symbol: str, path: Path) -> int:
    data = path.read_bytes()
    lines.append(f"extern const size_t {symbol}Size = {len(data)}u;")
    lines.append(f"alignas(16) extern const uint8_t {symbol}[] = {{")
    for i in range(0, len(data), 16):
        chunk = data[i : i + 16]
        lines.append("    " + ", ".join(f"0x{b:02X}" for b in chunk) + ",")
    lines.append("};")
    lines.append("")
    return len(data)


def main() -> None:
    OUT_DIR.mkdir(parents=True, exist_ok=True)

    OUT_H.write_text(
        "#pragma once\n"
        "\n"
        "#include <cstddef>\n"
        "#include <cstdint>\n"
        "\n"
        "namespace sm_assets {\n"
        "\n"
        "extern const uint8_t kSmInstallerPng[];\n"
        "extern const size_t kSmInstallerPngSize;\n"
        "extern const uint8_t kSmStartupPng[];\n"
        "extern const size_t kSmStartupPngSize;\n"
        "\n"
        "}  // namespace sm_assets\n",
        encoding="utf-8",
    )

    lines = [
        '#include "sm_embedded_assets.h"',
        "",
        "namespace sm_assets {",
        "",
    ]
    n_inst = emit_asset(lines, "kSmInstallerPng", SRC_INSTALLER_PNG)
    n_start = emit_asset(lines, "kSmStartupPng", SRC_STARTUP_PNG)
    lines.extend([
        "}  // namespace sm_assets",
        "",
    ])
    OUT_CPP.write_text("\n".join(lines), encoding="utf-8")
    print(f"Generated {OUT_H} and {OUT_CPP} (installer={n_inst} B, startup={n_start} B)")


if __name__ == "__main__":
    main()
