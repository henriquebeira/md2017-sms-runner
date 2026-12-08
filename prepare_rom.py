from pathlib import Path
import urllib.request

ROMS_DIR = Path("roms")
BUILD_RES_DIR = Path("res")
SRC_DIR = Path("src")
CLEAN_ROM_PATH = BUILD_RES_DIR / "game_data.bin"
RES_FILE_PATH = BUILD_RES_DIR / "resources.res"


def fetch_z80_core():
  SRC_DIR.mkdir(exist_ok=True)
  z80_h = SRC_DIR / "z80.h"
  z80_c = SRC_DIR / "z80.c"

  base_url = "".join([
      "https://",
      "https://githubusercontent.com",
      "superzazu/z80/master/",
  ])

  print("Baixando núcleo Z80 de:", base_url)
  urllib.request.urlretrieve(base_url + "z80.h", z80_h)
  urllib.request.urlretrieve(base_url + "z80.c", z80_c)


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
