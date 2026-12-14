## @file
#  @brief Share guest tool source order and behavior fixtures.

import os
from pathlib import Path
import subprocess


PROJECT_DIRECTORY = Path("bootstrap/guest/selfhost")


def job_contents(*lines: str) -> bytes:
    return ("\n".join(lines) + "\n").encode("ascii")


COMPILER_SOURCES = (
    *(f"toolchain/{name}.cc" for name in (
        "ctool", "elf32", "x86", "cupidc_pp", "cupidc_type", "cupidc_frontend",
        "cupidc_ir", "cupidc_emit",
        "cupidc_pp_lex", "cupidc_pp_expand", "cupidc_pp_condition", "cupidc_pp_directives",
        "cupidc_ir_assembly",
        "cupidc_ir_types",
        "cupidc_ir_stack",
        "cupidc_ir_expressions",
        "cupidc_ir_arithmetic",
        "cupidc_ir_stores",
        "cupidc_ir_initializers",
        "cupidc_ir_control",
        "cupidc_ir_functions",
        "cupidc_emit_asm",
        "cupidc_emit_asm_registers",
        "cupidc_emit_asm_x87",
        "cupidc_emit_calls",
        "cupidc_emit_data",
        "cupidc_emit_file_assembly",
        "cupidc_emit_float",
        "cupidc_emit_functions",
        "cupidc_emit_instructions",
        "cupidc_emit_types",
        "cupidc_emit_wide",
        "cupidc_emit_x86",
        "cupidc_frontend_addresses",
        "cupidc_frontend_assembly_operands",
        "cupidc_frontend_assembly_validation",
        "cupidc_frontend_attributes",
        "cupidc_frontend_bindings",
        "cupidc_frontend_composite",
        "cupidc_frontend_constant_expression",
        "cupidc_frontend_conversions",
        "cupidc_frontend_declarations",
        "cupidc_frontend_declarators",
        "cupidc_frontend_definitions",
        "cupidc_frontend_floating_constants",
        "cupidc_frontend_initializers",
        "cupidc_frontend_layout_queries",
        "cupidc_frontend_literals",
        "cupidc_frontend_operators",
        "cupidc_frontend_postfix",
        "cupidc_frontend_publish",
        "cupidc_frontend_statements",
        "cupidc_frontend_static_values",
        "cupidc_frontend_syntax_nodes",
        "cupidc_frontend_types",
    )),
    "toolchain/x86_decode.cc", "toolchain/x86_encode.cc",
    "toolchain/cupidc/guest/cupidc_engine.cc", "toolchain/shared/guest/guest_job.cc",
    "toolchain/cupidc/guest/cupidc_guest.cc", "toolchain/cupidc/guest/cupidc_bundle.cc",
    "toolchain/cupidobj.cc",
)


PEERS = {
    "cupidc": COMPILER_SOURCES,
    "cupidasm": (
        "toolchain/ctool.cc", "toolchain/elf32.cc", "toolchain/x86.cc", "toolchain/x86_decode.cc", "toolchain/x86_encode.cc",
        "toolchain/cupidasm.cc", "toolchain/cupidasm_elf.cc", "toolchain/cupidasm_expr.cc", "toolchain/cupidasm_layout.cc", "toolchain/cupidasm_lex.cc", "toolchain/cupidasm_parse.cc", "toolchain/cupidasm_raw.cc", "toolchain/cupiddis.cc", "toolchain/cupiddis_order.cc", "toolchain/cupiddis_policy.cc", "toolchain/cupiddis_raw.cc", "toolchain/cupiddis_render_code.cc", "toolchain/cupiddis_render_metadata.cc", "toolchain/shared/guest/guest_job.cc",
        "toolchain/cupidasm/guest/cupidasm_guest.cc",
    ),
    "cupiddis": (
        "toolchain/ctool.cc", "toolchain/elf32.cc", "toolchain/x86.cc", "toolchain/x86_decode.cc", "toolchain/x86_encode.cc",
        "toolchain/cupiddis.cc", "toolchain/cupiddis_order.cc", "toolchain/cupiddis_policy.cc", "toolchain/cupiddis_raw.cc", "toolchain/cupiddis_render_code.cc", "toolchain/cupiddis_render_metadata.cc", "toolchain/shared/guest/guest_job.cc", "toolchain/cupiddis/guest/cupiddis_guest.cc",
    ),
    "cupidld": (
        "toolchain/ctool.cc", "toolchain/elf32.cc", "toolchain/cupidld.cc",
        "toolchain/shared/guest/guest_job.cc", "toolchain/cupidld/guest/cupidld_guest.cc",
    ),
    "cupidobj": (
        "toolchain/ctool.cc", "toolchain/elf32.cc", "toolchain/cupidobj.cc",
        "toolchain/shared/guest/guest_job.cc", "toolchain/cupidobj/guest/cupidobj_guest.cc",
    ),
    "cupidbuild": (
        *COMPILER_SOURCES,
        "toolchain/cupidld.cc", "toolchain/cupidld/guest/cupidld_guest.cc", "toolchain/cupidbuild/guest/cupidbuild_guest.cc",
        "toolchain/cupidbuild/guest/cupidbuild_kernel.cc", "toolchain/cupidbuild/guest/cupidbuild_project.cc",
        "toolchain/cupidasm.cc", "toolchain/cupidasm_elf.cc", "toolchain/cupidasm_expr.cc", "toolchain/cupidasm_layout.cc", "toolchain/cupidasm_lex.cc", "toolchain/cupidasm_parse.cc", "toolchain/cupidasm_raw.cc", "toolchain/cupiddis.cc", "toolchain/cupiddis_order.cc", "toolchain/cupiddis_policy.cc", "toolchain/cupiddis_raw.cc", "toolchain/cupiddis_render_code.cc", "toolchain/cupiddis_render_metadata.cc", "toolchain/cupidasm/guest/cupidasm_guest.cc",
        "toolchain/cupidasm/guest/guest_raw_assembly.cc", "toolchain/cupidobj/guest/cupidinstall_guest.cc",
        "toolchain/cupiddis/guest/cupidksyms_guest.cc", "toolchain/cupidobj/guest/cupidobj_guest.cc",
        "toolchain/cupidbuild/guest/cupiddisk_guest.cc", "toolchain/fat16_stage.cc", "toolchain/fat16_names.cc",
        "toolchain/cupiddis/guest/cupiddis_guest.cc",
    ),
}


def hosted_disassembly(root: Path, source: Path, *options: str) -> bytes:
    seed = ("i386-windows/cupiddis.exe" if os.name == "nt" else "i386-linux/cupiddis.elf")
    return subprocess.run(
        [root / "bootstrap/seeds" / seed, *options, source],
        cwd=root, check=True, capture_output=True, timeout=60,
    ).stdout


def peer_fixture(root: Path, build: Path, peer: str) -> tuple[tuple[tuple[str, bytes], ...], tuple[str, ...], tuple[str, Path]]:
    if peer == "cupidc":
        request = ("cupidc.job", job_contents("/toolchain/ctool.cc", "/home/check.o"))
        return (request,), (), ("check.o", build / "ctool.o")
    if peer in ("cupidasm", "cupidbuild"):
        source = root / "src/kernel/cpu/isr.asm"
        name = "asm.job" if peer == "cupidbuild" else "cupidasm.job"
        jobs = ((name, job_contents("/disk/in.asm", "/home/check.o")),)
        if peer == "cupidbuild":
            jobs += (("cupidbuild.job", job_contents("assemble", "/home/asm.job")),)
        return jobs, (f"{source}:/in.asm",), ("check.o", source.with_suffix(".o"))
    if peer == "cupiddis":
        request = job_contents("/disk/in.o", "/home/check.txt")
        return (("cupiddis.job", request),), (f"{root / 'src/kernel/cpu/isr.o'}:/in.o",), (
            "check.txt", build / "isr-disassembly.txt",
        )
    if peer == "cupidld":
        request = job_contents("/home/hello.elf", "0x01c00000", "_start", "/disk/in.o")
        return (("cupidld.job", request),), (f"{root / 'user/build/hello.o'}:/in.o",), (
            "hello.elf", root / "user/build/hello",
        )
    from tools.checkout_paths import build_input

    source = "file_example_JPG_1MB.jpg"
    request = job_contents("/disk/in.jpg", "/home/check.o", "wrap-jpeg", f"/{source}")
    return (("cupidobj.job", request),), (f"{build_input(root, source)}:/in.jpg",), ("check.o", root / (source + ".o"))
