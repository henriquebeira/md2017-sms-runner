from pathlib import Path
import re
import sys
from translator_ops import translate_instruction
from translator_tables import clean_val, sanitize_label


def try_eval_const(expr: str) -> str:
  c = clean_val(expr)
  if re.fullmatch(r"[0-9a-fA-FxXbB\s\+\-\*\/\(\)\|\&\^\~\<\>]+", c):
    try:
      val = eval(c, {"__builtins__": None}, {})
      if isinstance(val, int):
        return hex(val & 0xFFFF)
    except Exception:
      pass
  return c


def sanitize_gas_line(line: str) -> str:
  # Converte binarios WLA-DX (%1010) para 0b1010 sem tocar em registradores (%d0, %a0, %sp)
  line = re.sub(r"%([01]{2,16})\b", r"0b\1", line)

  # Avalia ou limpa expressões imediatas #((...) & 0xFF) ou #((...) & 0xFFFF)
  def repl_imm(m):
    inner = m.group(1)
    mask = m.group(2)
    evaluated = try_eval_const(inner)
    if re.fullmatch(r"0x[0-9a-fA-F]+|\d+", evaluated):
      v = int(evaluated, 0) & (0xFF if mask == "0xFF" else 0xFFFF)
      return f"#{hex(v)}"
    if re.fullmatch(r"akmw_[a-zA-Z0-9_]+", inner.strip()):
      return f"#({inner.strip()} & {mask})"
    return "#0x00" if mask == "0xFF" else "#0x0000"

  line = re.sub(
      r"#\(\(([^)]+)\)\s*&\s*(0xFF|0xFFFF)\)", repl_imm, line
  )

  # Saneia diretivas .word para aceitar apenas números simples ou uma única label akmw_
  if line.strip().startswith(".word "):
    parts = [p.strip() for p in line.strip()[6:].split(",")]
    safe_parts = []
    for p in parts:
      inner = p.strip("()")
      if inner.endswith("& 0xFFFF"):
        inner = inner[:-8].strip("() ")
      evaluated = try_eval_const(inner)
      if re.fullmatch(r"0x[0-9a-fA-F]+|\d+", evaluated):
        safe_parts.append(hex(int(evaluated, 0) & 0xFFFF))
      elif re.fullmatch(r"akmw_[a-zA-Z0-9_]+", inner):
        safe_parts.append(f"({inner} & 0xFFFF)")
      else:
        safe_parts.append("0x0000")
    return "    .word " + ", ".join(safe_parts)

  # Saneia diretivas .byte
  if line.strip().startswith(".byte "):
    parts = [p.strip() for p in line.strip()[6:].split(",")]
    safe_parts = []
    for p in parts:
      if p.startswith('"') or p.startswith("'"):
        safe_parts.append(p)
        continue
      inner = p.strip("()")
      if inner.endswith("& 0xFF"):
        inner = inner[:-6].strip("() ")
      evaluated = try_eval_const(inner)
      if re.fullmatch(r"0x[0-9a-fA-F]+|\d+", evaluated):
        safe_parts.append(hex(int(evaluated, 0) & 0xFF))
      else:
        safe_parts.append("0x00")
    return "    .byte " + ", ".join(safe_parts)

  return line


def build_68k_source(akmw_src_dir: Path, out_s_path: Path):
  all_asm = sorted(akmw_src_dir.rglob("*.asm"))
  asm_files = [f for f in all_asm if "rev0" not in f.name.lower()]
  print(f"Processando {len(asm_files)} arquivos Assembly Z80...")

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
        defines[m_equ.group(1)] = try_eval_const(m_equ.group(2))
        continue
      m_lbl = re.match(r"^([a-zA-Z_][a-zA-Z0-9_]*):(.*)$", clean)
      if m_lbl:
        lbl_name = m_lbl.group(1)
        s_lbl = sanitize_label(lbl_name)
        if s_lbl not in labels:
          labels.add(s_lbl)
          labels.add(lbl_name)
          raw_lines.append(f"__LABEL__:{s_lbl}")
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
      ".align 2",
      "akmw_entry_point:",
  ]

  translated_count = 0
  for item in raw_lines:
    if item.startswith("__LABEL__:"):
      lbl = item.split(":", 1)[1]
      output_asm.append(".align 2")
      output_asm.append(f"{lbl}:")
    else:
      line_sub = item
      for k, v in defines.items():
        line_sub = re.sub(rf"\b{re.escape(k)}\b", v, line_sub)
      insts = translate_instruction(line_sub, labels)
      if insts:
        for inst in insts:
          output_asm.append(sanitize_gas_line(inst))
        translated_count += 1

  if "akmw_vblank_handler:" not in output_asm:
    output_asm.extend(["", ".align 2", "akmw_vblank_handler:", "    rts"])

  output_asm.append("    rts")
  out_s_path.parent.mkdir(parents=True, exist_ok=True)
  out_s_path.write_text("\n".join(output_asm) + "\n", encoding="utf-8")
  print(f"Tradução concluída: {translated_count} instruções 68k geradas!")


if __name__ == "__main__":
  src_dir = Path(sys.argv[1]) if len(sys.argv) > 1 else Path("akmw_repo/src")
  out_file = Path(sys.argv[2]) if len(sys.argv) > 2 else Path("src/akmw_68k.s")
  build_68k_source(src_dir, out_file)
