from pathlib import Path
import re
import sys
from translator_ops import translate_instruction
from translator_tables import clean_val, sanitize_label


def build_68k_source(akmw_src_dir: Path, out_s_path: Path):
  asm_files = sorted(akmw_src_dir.rglob("*.asm"))
  print(
      f"Encontrados {len(asm_files)} arquivos Assembly Z80 em"
      f" {akmw_src_dir}..."
  )

  labels = set()
  defines = {}
  raw_lines = []

  for fpath in asm_files:
    for line in fpath.read_text(encoding="utf-8", errors="ignore").splitlines():
      clean = line.split(";")[0].strip()
      if not clean:
        continue
      m_equ = re.match(
          r"^(?:\.define\s+)?([a-zA-Z_][a-zA-Z0-9_]*)\s+(?:equ|=)\s*(.+)$",
          clean,
          re.I,
      )
      if m_equ:
        defines[m_equ.group(1)] = clean_val(m_equ.group(2))
        continue
      m_lbl = re.match(r"^([a-zA-Z_][a-zA-Z0-9_]*):(.*)$", clean)
      if m_lbl:
        lbl_name = m_lbl.group(1)
        labels.add(lbl_name)
        raw_lines.append(f"{sanitize_label(lbl_name)}:")
        rest = m_lbl.group(2).strip()
        if rest:
          raw_lines.append(rest)
      else:
        raw_lines.append(clean)

  output_asm = [
      "/* GERADO AUTOMATICAMENTE POR z80_to_68k.py A PARTIR DE AKMW */",
      ".section .text",
      ".align 2",
      ".global akmw_init_native",
      ".global akmw_frame_native",
      "",
      "akmw_init_native:",
      "    movem.l %d2-%d7/%a2-%a6, -(%sp)",
      "    lea sms_mem, %a0",
      "    moveq #0, %d0",
      "    moveq #0, %d1",
      "    moveq #0, %d2",
      "    moveq #0, %d3",
      "    jsr akmw_entry_point",
      "    movem.l (%sp)+, %d2-%d7/%a2-%a6",
      "    rts",
      "",
      "akmw_frame_native:",
      "    movem.l %d2-%d7/%a2-%a6, -(%sp)",
      "    lea sms_mem, %a0",
      "    jsr akmw_vblank_handler",
      "    movem.l (%sp)+, %d2-%d7/%a2-%a6",
      "    rts",
      "",
      "akmw_entry_point:",
  ]

  translated_count = 0
  for item in raw_lines:
    if item.endswith(":"):
      output_asm.append(item)
    else:
      line_sub = item
      for k, v in defines.items():
        line_sub = re.sub(rf"\b{re.escape(k)}\b", v, line_sub)
      insts = translate_instruction(line_sub, labels)
      if insts:
        output_asm.extend(insts)
        translated_count += 1

  if "akmw_vblank_handler:" not in output_asm:
    output_asm.extend(["", "akmw_vblank_handler:", "    rts"])

  output_asm.append("    rts")
  out_s_path.parent.mkdir(parents=True, exist_ok=True)
  out_s_path.write_text("\n".join(output_asm) + "\n", encoding="utf-8")
  print(
      f"Tradução concluída: {len(labels)} labels e {translated_count}"
      f" instruções 68k geradas em {out_s_path}!"
  )


if __name__ == "__main__":
  src_dir = Path(sys.argv[1]) if len(sys.argv) > 1 else Path("/tmp/akmw/src")
  out_file = Path(sys.argv[2]) if len(sys.argv) > 2 else Path("src/akmw_68k.s")
  build_68k_source(src_dir, out_file)
