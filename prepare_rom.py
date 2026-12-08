from pathlib import Path

ROMS_DIR = Path("roms")
BUILD_RES_DIR = Path("res")
CLEAN_ROM_PATH = BUILD_RES_DIR / "game_data.bin"
RES_FILE_PATH = BUILD_RES_DIR / "resources.res"


def prepare():
  BUILD_RES_DIR.mkdir(exist_ok=True)
  sms_files = list(ROMS_DIR.glob("*.sms"))

  if not sms_files:
    raise FileNotFoundError("Nenhum arquivo .sms encontrado na pasta 'roms/'.")

  # Pega a primeira ROM .sms encontrada (ex: alexkidd.sms)
  target_rom = sms_files[0]
  data = bytearray(target_rom.read_bytes())

  # Remove cabeçalho copier de 512 bytes se o tamanho não for múltiplo de 16KB
  if len(data) % 16384 == 512:
    print(f"Removendo cabeçalho copier de 512 bytes de {target_rom.name}...")
    data = data[512:]

  # Salva o binário limpo para o compilador de recursos do SGDK
  CLEAN_ROM_PATH.write_bytes(data)

  # O rescomp resolve o caminho relativo à pasta 'res/', por isso usamos apenas "game_data.bin"
  res_content = (
      '// Gerado automaticamente por prepare_rom.py\nBIN sms_rom_data'
      ' "game_data.bin" 32768\n'
  )
  RES_FILE_PATH.write_text(res_content, encoding="utf-8")
  print(f"ROM '{target_rom.name}' ({len(data)} bytes) preparada com sucesso!")


if __name__ == "__main__":
  prepare()
