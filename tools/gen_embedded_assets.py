"""Generate embedded UI asset C/C++ tables for spacemarine-nx."""
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SRC_PNG = ROOT / "app" / "assets_ui" / "installer.png"
OUT_DIR = ROOT / "app" / "generated"
OUT_H = OUT_DIR / "sm_embedded_assets.h"
OUT_CPP = OUT_DIR / "sm_embedded_assets.cpp"


def main() -> None:
    data = SRC_PNG.read_bytes()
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
        "\n"
        "}  // namespace sm_assets\n",
        encoding="utf-8",
    )

    lines = [
        '#include "sm_embedded_assets.h"',
        "",
        "namespace sm_assets {",
        "",
        f"extern const size_t kSmInstallerPngSize = {len(data)}u;",
        "alignas(16) extern const uint8_t kSmInstallerPng[] = {",
    ]
    for i in range(0, len(data), 16):
        chunk = data[i : i + 16]
        lines.append("    " + ", ".join(f"0x{b:02X}" for b in chunk) + ",")
    lines.extend([
        "};",
        "",
        "}  // namespace sm_assets",
        "",
    ])
    OUT_CPP.write_text("\n".join(lines), encoding="utf-8")
    print(f"Generated {OUT_H} and {OUT_CPP} ({len(data)} bytes from {SRC_PNG.name})")


if __name__ == "__main__":
    main()
