from pathlib import Path
import urllib.request

ROMS_DIR = Path("roms")
BUILD_RES_DIR = Path("res")
SRC_DIR = Path("src")
CLEAN_ROM_PATH = BUILD_RES_DIR / "game_data.bin"
RES_FILE_PATH = BUILD_RES_DIR / "resources.res"

# Núcleo Z80 leve em C ANSI (sem dependências externas)
Z80_H_URL = (
    "https://githubusercontent.com"
)
Z80_C_URL = (
    "https://githubusercontent.com"
)


def fetch_z80_core():
  SRC_DIR.mkdir(exist_ok=True)
  z80_h = SRC_DIR / "z80.h"
  z80_c = SRC_DIR / "z80.c"

  if not z80_h.exists():
    print("Baixando z80.h...")
    urllib.request.urlretrieve(Z80_H_URL, z80_h)
  if not z80_c.exists():
    print("Baixando z80.c...")
    urllib.request.urlretrieve(Z80_C_URL, z80_c)


def prepare():
  fetch_z80_core()
  BUILD_RES_DIR.mkdir(exist_ok=True)
  sms_files = list(ROMS_DIR.glob("*.sms"))

  if not sms_files:
    raise FileNotFoundError("Nenhum arquivo .sms encontrado na pasta 'roms/'.")

  target_rom = sms_files[0]
  data = bytearray(target_rom.read_bytes())

  if len(data) % 16384 == 512:
    data = data[512:]

  CLEAN_ROM_PATH.write_bytes(data)

  res_content = (
      '// Gerado automaticamente por prepare_rom.py\nBIN sms_rom_data'
      ' "game_data.bin" 32768\n'
  )
  RES_FILE_PATH.write_text(res_content, encoding="utf-8")
  print(f"ROM '{target_rom.name}' e núcleo Z80 prontos!")


if __name__ == "__main__":
  prepare()
