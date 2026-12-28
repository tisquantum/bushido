#!/bin/sh
# Standalone POSIX verification build script generated from this repository's build tables.
set -eu
TARGET='bushidoblade'; PRIMARY_KIT_VAR='PSYQ_3_6'
CONFIG_DIR='config/bushidoblade'
BUILD_MODE='full-source'
NEEDS_DOS=1
NEEDS_DIRECT_CC=0
NEEDS_GNU_AS=0
NEEDS_EXTERNAL_TOOLS=0
HAS_ASSETS=1; HAS_STATED=0; HAS_UNIT_RECIPES=0; COMMONS_ORDER='config/bushidoblade/commons.tsv'
usage() {
    cat <<'EOF'
Usage: sh build.sh [--build-dir DIR] [--report DIR] [-j|--jobs N] [PROGRAM...]
Kits (psyq-3.6): PSYQ_3_6, PSYQ_3_3_DOS, PSYQ_3_5_DOS, PSYQ_3_6_DOS | PSYQ_ROOTS / PSYQ_ROOTS_LINES
Host: HOST_CC (C99 compiler), JOBS (default: CPU count), WIN32_RUNNER, DOS_RUNNER / DOS_RUNNER_BIN (+ DOS_RUNNER_ARGS)
Retail executables: <PROGRAM>_EXE (see config/bushidoblade/link/programs.tsv) or ORIG_DIR
EOF
}
export MSYS_NO_PATHCONV=1; export MSYS2_ARG_CONV_EXCL='*'
unset C_INCLUDE_PATH CPLUS_INCLUDE_PATH GCC_EXEC_PREFIX COMPILER_PATH SN_PATH PSYQ_PATH
IS_WINDOWS=0
case "$(uname -s 2>/dev/null || echo unknown)" in
    MINGW*|MSYS*|CYGWIN*) IS_WINDOWS=1 ;;
    *) [ "${OS:-}" = "Windows_NT" ] && IS_WINDOWS=1 ;;
esac

host_path() {
    if [ "$IS_WINDOWS" = "1" ] && command -v cygpath >/dev/null 2>&1; then
        cygpath -w "$1"
    else
        printf '%s\n' "$1"
    fi
}

# Resolve a directory to its physical absolute path with CDPATH suppressed so
# build, tool, header, and kit-library paths survive per-unit and link cwd changes.
resolve_physical_dir() (
    [ -n "${1:-}" ] || exit 1
    case "$1" in -*) set -- "./$1" ;; esac
    CDPATH= cd -P "$1" && pwd -P
)

file_sha256() {
    if command -v sha256sum >/dev/null 2>&1; then
        sha256sum "$1" | awk '{print tolower($1)}'
    elif command -v shasum >/dev/null 2>&1; then
        shasum -a 256 "$1" | awk '{print tolower($1)}'
    else
        echo "error: sha256sum or shasum is required" >&2
        exit 1
    fi
}
tool_path() {
    if [ "$IS_WINDOWS" = "1" ] && command -v cygpath >/dev/null 2>&1; then
        cygpath -m "$1"
    else
        printf '%s\n' "$1"
    fi
}

ensure_host_tool() {
    _ht_src="$1" _ht_base="$2"
    _ht_exe="$_ht_base"
    [ "$IS_WINDOWS" = "1" ] && _ht_exe="${_ht_base}.exe"
    _ht_stamp="${_ht_exe}.sha256"
    _ht_sha=$(file_sha256 "$_ht_src")
    if [ -x "$_ht_exe" ] && [ -f "$_ht_stamp" ] && [ "$(cat "$_ht_stamp")" = "$_ht_sha" ]; then
        printf '%s\n' "$_ht_exe"
        return 0
    fi
    mkdir -p "$(dirname "$_ht_exe")"
    _ht_tsrc=$(tool_path "$_ht_src")
    _ht_tmp="${_ht_exe}.tmp$$"
    [ "$IS_WINDOWS" = "1" ] && _ht_tmp="${_ht_base}.tmp$$.exe"
    _ht_ttmp=$(tool_path "$_ht_tmp")
    _ht_ok=0
    if [ -n "${HOST_CC:-}" ]; then
        # shellcheck disable=SC2086
        case "$HOST_CC" in
            *cl|*cl.exe|*CL|*CL.EXE)
                _ht_cdir="$(dirname "$_ht_exe")/cl.$$"
                mkdir -p "$_ht_cdir"
                (cd "$_ht_cdir" && $HOST_CC /nologo /O2 "/Fe:${_ht_ttmp}" "$_ht_tsrc" >&2) && _ht_ok=1
                rm -rf "$_ht_cdir"
                ;;
            *)
                $HOST_CC -std=c99 -O2 -Wall -Wextra "$_ht_tsrc" -o "$_ht_ttmp" >&2 && _ht_ok=1
                ;;
        esac
    else
        for _ht_cand in cc gcc clang; do
            if command -v "$_ht_cand" >/dev/null 2>&1; then
                if "$_ht_cand" -std=c99 -O2 -Wall -Wextra "$_ht_tsrc" -o "$_ht_ttmp" >&2; then
                    _ht_ok=1
                    break
                fi
            fi
        done
        if [ "$_ht_ok" = "0" ] && command -v zig >/dev/null 2>&1; then
            if zig cc -std=c99 -O2 -Wall -Wextra "$_ht_tsrc" -o "$_ht_ttmp" >&2; then
                _ht_ok=1
            fi
        fi
        if [ "$_ht_ok" = "0" ] && command -v cl >/dev/null 2>&1; then
            _ht_cdir="$(dirname "$_ht_exe")/cl.$$"
            mkdir -p "$_ht_cdir"
            if (cd "$_ht_cdir" && cl /nologo /O2 "/Fe:${_ht_ttmp}" "$_ht_tsrc" >&2); then
                _ht_ok=1
            fi
            rm -rf "$_ht_cdir"
        fi
    fi
    if [ "$_ht_ok" != "1" ] || [ ! -f "$_ht_tmp" ]; then
        rm -f "$_ht_tmp"
        echo "error: failed to compile $_ht_src (set HOST_CC to a C99 compiler such as cc, gcc, clang, 'zig cc', or cl)" >&2
        return 1
    fi
    mv "$_ht_tmp" "$_ht_exe"
    printf '%s\n' "$_ht_sha" > "$_ht_stamp"
    printf '%s\n' "$_ht_exe"
}
detect_jobs() {
    if [ -n "${JOBS:-}" ]; then
        printf '%s\n' "$JOBS"
    elif command -v nproc >/dev/null 2>&1; then
        nproc
    elif command -v sysctl >/dev/null 2>&1 && sysctl -n hw.ncpu >/dev/null 2>&1; then
        sysctl -n hw.ncpu
    elif command -v getconf >/dev/null 2>&1 && getconf _NPROCESSORS_ONLN >/dev/null 2>&1; then
        getconf _NPROCESSORS_ONLN
    elif [ -n "${NUMBER_OF_PROCESSORS:-}" ]; then
        printf '%s\n' "$NUMBER_OF_PROCESSORS"
    else
        printf '4\n'
    fi
}

run_parallel_jobs() {
    _rp_max="$1" _rp_list="$2" _rp_fn="$3"
    case "$_rp_max" in
        ''|*[!0-9]*) _rp_max=1 ;;
    esac
    [ "$_rp_max" -ge 1 ] || _rp_max=1
    if [ "$_rp_max" -eq 1 ]; then
        while IFS= read -r _rp_item; do
            [ -n "$_rp_item" ] || continue
            "$_rp_fn" "$_rp_item" || return $?
        done < "$_rp_list"
        return 0
    fi
    _rp_pids="" _rp_count=0 _rp_fail=0
    while IFS= read -r _rp_item; do
        [ -n "$_rp_item" ] || continue
        ( "$_rp_fn" "$_rp_item" ) &
        _rp_pids="${_rp_pids:+$_rp_pids }$!"
        _rp_count=$((_rp_count + 1))
        if [ "$_rp_count" -ge "$_rp_max" ]; then
            _rp_head="${_rp_pids%% *}"
            if [ "$_rp_head" = "$_rp_pids" ]; then
                _rp_pids=""
            else
                _rp_pids="${_rp_pids#* }"
            fi
            _rp_count=$((_rp_count - 1))
            wait "$_rp_head" || _rp_fail=1
            if [ "$_rp_fail" != "0" ]; then
                for _rp_rest in $_rp_pids; do wait "$_rp_rest" || true; done
                return 1
            fi
        fi
    done < "$_rp_list"
    for _rp_rest in $_rp_pids; do
        wait "$_rp_rest" || _rp_fail=1
    done
    [ "$_rp_fail" = "0" ]
}
TAB=$(printf '\t'); CR=$(printf '\r')
run_win32() { if [ -n "${WIN32_RUNNER:-}" ]; then $WIN32_RUNNER "$@"; elif [ "$IS_WINDOWS" = "1" ]; then "$@"; else echo "error: Win32 tool requires WIN32_RUNNER on this host" >&2; exit 1; fi; }
run_dos() {
    _dp="$(host_path "$1")" || return; shift
    if [ -n "${DOS_RUNNER_BIN:-}" ]; then "$DOS_RUNNER_BIN" ${DOS_RUNNER_ARGS:-} "$_dp" "$@"
    elif [ -n "${DOS_RUNNER:-}" ]; then $DOS_RUNNER "$_dp" "$@"
    else echo "error: DOS tool requires DOS_RUNNER or DOS_RUNNER_BIN" >&2; exit 1; fi
}
run_tool() { _os="$1"; shift; if [ "$_os" = "dos" ]; then run_dos "$@"; else run_win32 "$@"; fi; }
BUILD_DIR="${BUILD_DIR:-}" REPORT_DIR="" WANT_BUILDS=""
while [ "$#" -gt 0 ]; do
    case "$1" in
        -h|--help) usage; exit 0 ;;
        --build-dir) BUILD_DIR="$2"; shift 2 ;; --build-dir=*) BUILD_DIR="${1#*=}"; shift ;;
        --report) REPORT_DIR="$2"; shift 2 ;; --report=*) REPORT_DIR="${1#*=}"; shift ;;
        --jobs|-j) JOBS="$2"; shift 2 ;; --jobs=*) JOBS="${1#*=}"; shift ;; -j*) JOBS="${1#-j}"; shift ;;
        -*) echo "error: unknown option $1" >&2; usage >&2; exit 2 ;;
        *) WANT_BUILDS="$WANT_BUILDS $1"; shift ;;
    esac
done
ROOT="$(resolve_physical_dir .)"; [ -n "$BUILD_DIR" ] || BUILD_DIR="$ROOT/build-verify"
case "$BUILD_DIR" in -*) BUILD_DIR="./$BUILD_DIR" ;; esac
mkdir -p "$BUILD_DIR/tmp" "$BUILD_DIR/gen" "$BUILD_DIR/work" "$BUILD_DIR/out" "$BUILD_DIR/libobjs" "$BUILD_DIR/tool"
JOBS="$(detect_jobs)"; if [ "$NEEDS_DOS" = "1" ]; then JOBS=1; fi
BUILD_DIR="$(resolve_physical_dir "$BUILD_DIR")"; export TMPDIR="$(host_path "$BUILD_DIR/tmp")"
[ -n "${DOS_RUNNER_BIN:-}" ] || [ -n "${DOS_RUNNER:-}" ] || { echo "error: DOS period tools require DOS_RUNNER or DOS_RUNNER_BIN" >&2; exit 1; }
kit_root_lines() {
    _last="$1"; shift; if [ "$#" -gt 0 ]; then printf '%s\n' "$@"; fi
    if [ -n "${PSYQ_ROOTS_LINES:-}" ]; then printf '%s\n' "$PSYQ_ROOTS_LINES"; else for _extra in ${PSYQ_ROOTS:-}; do printf '%s\n' "$_extra"; done; fi
    if [ -n "$_last" ]; then printf '%s\n' "$_last"; fi
}
find_tool() {
    _fname="$1" _want="$2" _kvar="$3"; shift 3; _listf="$BUILD_DIR/tmp/find_tool.list" _wrong=""
    while IFS= read -r _dir; do
        [ -n "$_dir" ] && [ -d "$_dir" ] || continue; _dir=$(resolve_physical_dir "$_dir" 2>/dev/null) || continue
        find "$_dir" -type f -iname "$_fname" 2>/dev/null > "$_listf" || true
        while IFS= read -r _cand; do
            [ -n "$_cand" ] || continue; _got=$(file_sha256 "$_cand")
            if [ "$_got" = "$_want" ]; then printf '%s\n' "$_cand"; return 0; fi; _wrong="$_wrong $_cand($_got)"
        done < "$_listf"
    done <<KIT_ROOT_LINES
$(kit_root_lines "" "$@")
KIT_ROOT_LINES
    if [ -n "$_wrong" ]; then echo "error: $_fname expected sha256 $_want (set $_kvar), found:$_wrong" >&2
    else echo "error: $_fname (sha256 $_want) not found (set $_kvar, PSYQ_ROOTS_LINES or PSYQ_ROOTS)" >&2; fi; return 1
}
TOOL_ERR=0
TOOL_CPP_0=$(find_tool 'CPPPSX.EXE' '130748835d42c59880ee0d33dd0313d4c9b1a48ad5c2d67e2a3c34419590d4ec' PSYQ_3_6 "${PSYQ_3_6:-}") || TOOL_ERR=1
TOOL_ASMPSX_1=$(find_tool 'ASMPSX.EXE' 'a004d4befb77bcbadfd6b042bd5f384bd33ee16061f694812ccb9a8a4c661fe5' PSYQ_3_6 "${PSYQ_3_6:-}") || TOOL_ERR=1
TOOL_DMPSX_2=$(find_tool 'DMPSX.EXE' 'd4b19e89d485fb5536303200f7dd53e328178d9b5e80fe079a7d4ce36955eb92' PSYQ_3_6 "${PSYQ_3_6:-}") || TOOL_ERR=1
TOOL_LINK_3=$(find_tool 'PSYLINK.EXE' '39c9e16ba84ddfb366004dc36f9c0b5a30f9908e56f8fca4b06ddb6eb748243b' PSYQ_3_3_DOS "${PSYQ_3_3_DOS:-}") || TOOL_ERR=1
TOOL_CC1_4=$(find_tool 'CC1PSX.EXE' '5594a2241d1ddaa26a61a68597d529faf9a843f89b7c288671bb325b8bc72f90' PSYQ_3_6 "${PSYQ_3_6:-}") || TOOL_ERR=1
TOOL_AS_5=$(find_tool 'ASPSX.EXE' 'b52bf3d40a516333e679f18e9297883158e3015e8d97ac501e108b049617ce41' PSYQ_3_3_DOS "${PSYQ_3_3_DOS:-}") || TOOL_ERR=1
TOOL_CC1_6=$(find_tool 'CC1PSX.EXE' '6587ed37f9f8795f8e47601d3a71167e93c832959f2f314e08d11c53be04661e' PSYQ_3_5_DOS "${PSYQ_3_5_DOS:-}") || TOOL_ERR=1
TOOL_AS_7=$(find_tool 'ASPSX.EXE' '313b950580ab63eeed5c69f1adc96628c65b20ab5f6e5438cb414eae22c8c68b' PSYQ_3_6_DOS "${PSYQ_3_6_DOS:-}") || TOOL_ERR=1
TOOL_AS_8=$(find_tool 'ASPSX.EXE' '7f928fa89e143facd75737822b08bb63fb41a06415ba943393db727aa398efc8' PSYQ_3_6 "${PSYQ_3_6:-}") || TOOL_ERR=1
TOOLOS_CPP_0=win32; TOOLOS_ASMPSX_1=win32; TOOLOS_DMPSX_2=win32; TOOLOS_LINK_3=dos; TOOLOS_CC1_4=win32; TOOLOS_AS_5=dos; TOOLOS_CC1_6=dos; TOOLOS_AS_7=dos; TOOLOS_AS_8=win32
[ "$TOOL_ERR" = "0" ] || { echo "error: one or more required period tools are missing or mismatched" >&2; exit 1; }
T_CPP="$TOOL_CPP_0"; T_DMPSX="$TOOL_DMPSX_2"; T_LINK="$TOOL_LINK_3"; T_LINK_OS="$TOOLOS_LINK_3"
T_ASMPSX="$TOOL_ASMPSX_1"
eval "PRIMARY_KIT=\${PSYQ_3_6:-}"; INCLUDE_KIT=''
find_sdk_subdir() {
    _sd_subs="$1"; shift
    while IFS= read -r _root; do
        [ -n "$_root" ] && [ -d "$_root" ] || continue; _root=$(resolve_physical_dir "$_root" 2>/dev/null) || continue
        for _sub in $_sd_subs; do if [ -d "$_root/$_sub" ] && resolve_physical_dir "$_root/$_sub" 2>/dev/null; then return 0; fi; done
    done <<KIT_ROOT_LINES
$(kit_root_lines "" "$@")
KIT_ROOT_LINES
    return 1
}
SDK_INC=$(find_sdk_subdir "PSX/INCLUDE psx/include INCLUDE include" "$INCLUDE_KIT" "$PRIMARY_KIT") || { echo "error: PSX/INCLUDE not found ($PRIMARY_KIT_VAR)" >&2; exit 1; }
HDR_ERR=0
while read -r _hsha _hrel; do
    [ -n "$_hsha" ] || continue; _hfile="$SDK_INC/$_hrel"; [ -f "$_hfile" ] || _hfile="$SDK_INC/$(printf '%s' "$_hrel" | tr '[:upper:]' '[:lower:]')"
    if [ ! -f "$_hfile" ]; then echo "error: missing SDK header $_hrel in $SDK_INC" >&2; HDR_ERR=1; continue; fi
    _got=$(file_sha256 "$_hfile"); [ "$_got" = "$_hsha" ] || { echo "error: SDK header $_hrel sha256 $_got != $_hsha" >&2; HDR_ERR=1; }
done < "$ROOT/$CONFIG_DIR/headers.sha256"
[ "$HDR_ERR" = "0" ] || exit 1; echo "Verified tools and SDK headers."
BUILD_TOOL=$(ensure_host_tool "$ROOT/$CONFIG_DIR/build_tool.c" "$BUILD_DIR/tool/build_tool")
inspect_sn_obj() { "$BUILD_TOOL" inspect-sn-obj "$(tool_path "$1")"; }
pack_lib_fast() { "$BUILD_TOOL" pack-sn-lib "$(tool_path "$1")" "$2" "$(tool_path "$3")"; }
cpe_to_exe_fast() { "$BUILD_TOOL" cpe-to-exe "$(tool_path "$1")" "$(tool_path "$2")" "$3" "${4:-psx-exe}"; }
resolve_repo_path() { case "$1" in /*|[A-Za-z]:/*) printf '%s\n' "$1" ;; *) printf '%s\n' "$ROOT/$1" ;; esac; }
emit_order_sbss_bss() { _co=$(resolve_repo_path "${6:-$COMMONS_ORDER}"); "$BUILD_TOOL" emit-order-sbss-bss "$1" "$(tool_path "$2")" "$(tool_path "$3")" "$(tool_path "$_co")" "$5" "$(tool_path "$4")"; }
emit_per_object_bss() { _co=$(resolve_repo_path "${4:-$COMMONS_ORDER}"); "$BUILD_TOOL" emit-per-object-bss "$1" "$(tool_path "$2")" "$(tool_path "$_co")" "$(tool_path "$3")"; }
materialize_assets() {
    _prog="$1" _exe="$2" _fmt="${3:-psx-exe}" _load="${4:-0}"
    [ -f "$ROOT/$CONFIG_DIR/assets.tsv" ] || return 0
    awk -F '\t' -v p="$_prog" '!/^#/ && $1!="include" && NF>=10 && $4==p { gsub(/\r/, ""); print $1 "\t" $5 "\t" $6 "\t" $8 "\t" $10 }' "$ROOT/$CONFIG_DIR/assets.tsv" > "$BUILD_DIR/tmp/assets.list"
    while IFS="$TAB" read -r _inc _addr _sz _asha _layout; do
        [ -n "$_inc" ] || continue; mkdir -p "$BUILD_DIR/gen/$(dirname "$_inc")"
        "$BUILD_TOOL" extract-ps1-asset "$(tool_path "$_exe")" "$_fmt" "${_load:-0}" "$_addr" "$_sz" "$_asha" "$_layout" "$(tool_path "$BUILD_DIR/gen/$_inc")"
    done < "$BUILD_DIR/tmp/assets.list"
}
H_GEN="$(host_path "$BUILD_DIR/gen")"; H_SDK="$(host_path "$SDK_INC")"
compile_c() {
    _src="$1" _out="$2" _cc1="$3" _cc1os="$4" _cflags="$5" _as="$6" _asos="$7" _div="$8" _pflag="$9"
    shift 9; _def="$1" _hinc="$2" _w="$3"
    _lang="-lang-c" _input="in.i" _pp="-D__GNUC__=2 -Dmips -D__mips__ -D__mips -Dpsx -D__psx__ -D__psx -D_PSYQ -D__EXTENSIONS__ -D_MIPSEL -D__CHAR_UNSIGNED__ -D_LANGUAGE_C -DLANGUAGE_C"
    rm -rf "$_w" && mkdir -p "$_w"; _sdir="$(host_path "$(dirname "$_src")")"
    _gflag=$(printf '%s\n' "$_cflags" | awk '{for(i=1;i<=NF;i++) if($i~/^-G[0-9]+$/) print $i}')
    _opt_def=""; case " $_cflags " in *" -O0 "*) ;; *) _opt_def="-D__OPTIMIZE__" ;; esac
    _dflag=""; [ "$_def" = "-" ] || for _d in $_def; do _dflag="$_dflag -D$_d"; done
    _divflag=""; [ "$_div" = "no" ] && _divflag="-0"; _as_p=""; [ "$_pflag" = "yes" ] && _as_p="-P"
    (
        cd "$_w"; _hw="$(host_path "$_w")"; export TMPDIR="$_hw" TMP="$_hw" TEMP="$_hw"
        run_win32 "$T_CPP" -undef "$_lang" $_pp $_opt_def $_dflag "-I${_sdir}/" "-I${_hinc}/" "-I${H_GEN}/" "-I${H_SDK}/" "$(host_path "$_src")" "$_input"
        run_tool "$_cc1os" "$_cc1" -quiet $_cflags "$_input" -o "in.s"
        run_tool "$_asos" "$_as" -q $_as_p $_gflag $_divflag "in.s" -o "out.obj"
        inspect_sn_obj "out.obj" > "out.meta"
        if [ -n "$T_DMPSX" ] && grep -q '^PLACEHOLDER' "out.meta"; then run_win32 "$T_DMPSX" "out.obj" -b >/dev/null; inspect_sn_obj "out.obj" > "out.meta"; fi
        cp "out.obj" "$_out"; cp "out.meta" "${_out}.meta"
    )
}
assemble_s() {
    _src="$1" _out="$2" _as="$3" _asos="$4" _cflags="$5" _div="$6" _pflag="$7" _def="$8" _hinc="$9"; shift 9; _w="$1"
    rm -rf "$_w" && mkdir -p "$_w"; _sdir="$(host_path "$(dirname "$_src")")"
    _gflag=$(printf '%s\n' "$_cflags" | awk '{for(i=1;i<=NF;i++) if($i~/^-G[0-9]+$/) print $i}')
    _opt_def=""; case " $_cflags " in *" -O0 "*) ;; *) _opt_def="-D__OPTIMIZE__" ;; esac
    _divflag=""; [ "$_div" = "no" ] && _divflag="-0"; _as_p=""; [ "$_pflag" = "yes" ] && _as_p="-P"
    (
        cd "$_w"; _hw="$(host_path "$_w")"; export TMPDIR="$_hw" TMP="$_hw" TEMP="$_hw"
        cp "$_src" "raw.s"; _in="raw.s"
        if grep -Eq '^[[:space:]]*#[[:space:]]*(include|define|undef|if|ifdef|ifndef|elif|else|endif)\b' "raw.s"; then
            _dflag=""; [ "$_def" = "-" ] || for _d in $_def; do _dflag="$_dflag -D$_d"; done
            run_win32 "$T_CPP" -undef -lang-asm -traditional -P -D__GNUC__=2 -Dmips -D__mips__ -D__mips -Dpsx -D__psx__ -D__psx -D_PSYQ -D__EXTENSIONS__ -D_MIPSEL -D__CHAR_UNSIGNED__ -D_LANGUAGE_ASSEMBLY -DLANGUAGE_ASSEMBLY $_opt_def $_dflag "-I${_sdir}/" "-I${_hinc}/" "-I${H_GEN}/" "-I${H_SDK}/" "raw.s" "pp.s"
            _in="pp.s"
        fi
        if [ -z "$T_ASMPSX" ] || grep -Eiq '^[[:space:]]*\.globl\b' "$_in"; then
            run_tool "$_asos" "$_as" -q $_as_p $_gflag $_divflag "$_in" -o "out.obj"; inspect_sn_obj "out.obj" > "out.meta"
            if [ -n "$T_DMPSX" ] && grep -q '^PLACEHOLDER' "out.meta"; then run_win32 "$T_DMPSX" "out.obj" -b >/dev/null; inspect_sn_obj "out.obj" > "out.meta"; fi
        else
            _eflag=""; [ "$_def" = "-" ] || for _d in $_def; do case "$_d" in *=*) _eflag="${_eflag:+$_eflag }/e $_d" ;; *) _eflag="${_eflag:+$_eflag }/e ${_d}=1" ;; esac; done
            printf '/l /q %s /j %s /j %s /j %s /j %s %s,out.obj\r\n' "$_eflag" "$_sdir" "$_hinc" "$H_GEN" "$H_SDK" "$_in" > "asmpsx.rsp"
            run_win32 "$T_ASMPSX" "@asmpsx.rsp"; inspect_sn_obj "out.obj" > "out.meta"
            if [ -n "$T_DMPSX" ] && grep -Eiq '^[[:space:]]*#?[[:space:]]*include\b' "raw.s" && grep -q '^PLACEHOLDER' "out.meta"; then run_win32 "$T_DMPSX" "out.obj" -b >/dev/null; inspect_sn_obj "out.obj" > "out.meta"; fi
        fi
        cp "out.obj" "$_out"; cp "out.meta" "${_out}.meta"
    )
}
set_recipe_var() { case "$2" in TOOL:*) eval "$1=\"\$TOOL_${2#TOOL:}\"" ;; TOOLOS:*) eval "$1=\"\$TOOLOS_${2#TOOLOS:}\"" ;; ENV:*) eval "$1=\${2#ENV:}" ;; LIT:*) eval "$1=\${2#LIT:}" ;; -) eval "$1=''" ;; *) eval "$1=\$2" ;; esac; }
lookup_recipe() {
    _lr_scope="$1" _lr_key="$2" _lr_glob="${3:-0}"
    while IFS="$TAB" read -r _r_sc _r_pat _r_cc _r_ccos _r_cf _r_as _r_asos _r_div _r_pf _r_asf _r_cxx _r_cxxos _r_cxxf _r_cxxpp; do
        [ "$_r_sc" = "$_lr_scope" ] || continue; _r_cxxpp="${_r_cxxpp%"$CR"}" _lr_hit=0
        if [ "$_lr_glob" = "1" ]; then case "$_r_pat" in *'*'*|*'?'*|*'['*) case "$_lr_key" in $_r_pat) _lr_hit=1 ;; esac ;; *) if [ "$_lr_key" = "$_r_pat" ]; then _lr_hit=1; fi ;; esac
        elif [ "$_lr_key" = "$_r_pat" ]; then _lr_hit=1; fi
        if [ "$_lr_hit" = "1" ]; then
            set_recipe_var R_CC1 "$_r_cc"; set_recipe_var R_CC1OS "$_r_ccos"; set_recipe_var R_CFLAGS "$_r_cf"; set_recipe_var R_AS "$_r_as"; set_recipe_var R_ASOS "$_r_asos"; R_DIV="$_r_div"; R_PFLAG="$_r_pf"
            set_recipe_var R_ASFLAGS "$_r_asf"; set_recipe_var R_CXX "$_r_cxx"; set_recipe_var R_CXXOS "$_r_cxxos"; set_recipe_var R_CXX_FLAGS "$_r_cxxf"; set_recipe_var R_CXX_PP "$_r_cxxpp"; return 0
        fi
    done < "$ROOT/$CONFIG_DIR/link/recipes.tsv"
    return 1
}
select_program_recipe() { lookup_recipe program "$1" 0 || lookup_recipe default '*' 0; }
select_unit_recipe() { lookup_recipe unit "$2" 1 || select_program_recipe "$1"; }
select_library_recipe() { lookup_recipe module "${1}:${2}" 0 || lookup_recipe library "$1" 0 || { echo "error: no compiled library recipe for $1" >&2; exit 1; }; }
H_LIB_INC="$(host_path "$ROOT/include")"
compile_lib_member() (
    _u_idx="${1%%"$TAB"*}" _mobj="${1#*"$TAB"}"; _mobj="${_mobj%"$CR"}" _stem="${_mobj%.obj}"
    _mname=$(basename "$_stem") _flat=$(printf '%s' "$_stem" | tr '/\\' '__') _ldir="$_cur_lib_dir"
    _dst="$BUILD_DIR/libobjs/${_cur_lib}_${_flat}.obj" _wdir="$BUILD_DIR/work/lib_${_cur_lib}_${_u_idx}"
    select_library_recipe "$_cur_lib" "$(printf '%s' "$_mname" | tr '[:lower:]' '[:upper:]')"
    if [ -f "$ROOT/$_ldir/${_stem}.c" ]; then
        compile_c "$ROOT/$_ldir/${_stem}.c" "$_dst" "$R_CC1" "$R_CC1OS" "$R_CFLAGS" "$R_AS" "$R_ASOS" "$R_DIV" "$R_PFLAG" "-" "$H_LIB_INC" "$_wdir"
    elif [ -f "$ROOT/$_ldir/${_stem}.s" ]; then
        assemble_s "$ROOT/$_ldir/${_stem}.s" "$_dst" "$R_AS" "$R_ASOS" "$R_CFLAGS" "$R_DIV" "$R_PFLAG" "-" "$H_LIB_INC" "$_wdir"
    else echo "error: missing library source for $_cur_lib:$_stem in $_ldir" >&2; exit 1; fi
)
LIB_MOD_COUNT=0
awk -F '\t' -v mode="$BUILD_MODE" '!/^#/ && $1!="library" && $2!="-" && (mode=="full-source" || $3=="-") { gsub(/\r/, ""); print $1 "\t" $2 "\t" $5 }' "$ROOT/$CONFIG_DIR/libraries.tsv" > "$BUILD_DIR/tmp/src_libs.list"
while IFS="$TAB" read -r _lib _lst _clisting; do
    [ -n "$_lib" ] || continue; _cur_lib="$_lib" _cur_lib_dir="$(dirname "$_lst")" _spec="$BUILD_DIR/libobjs/${_lib}.spec"; : > "$_spec"
    awk '!/^[[:space:]]*;/ && NF>0 { gsub(/\r/, ""); printf "%d\t%s\n", n++, $1 }' "$ROOT/$_lst" > "$BUILD_DIR/tmp/lib_units.list"
    run_parallel_jobs "$JOBS" "$BUILD_DIR/tmp/lib_units.list" compile_lib_member
    while IFS="$TAB" read -r _u_idx _mobj; do
        [ -n "$_mobj" ] || continue; _stem="${_mobj%.obj}" _mname=$(basename "$_stem") _flat=$(printf '%s' "$_stem" | tr '/\\' '__')
        _dst="$BUILD_DIR/libobjs/${_lib}_${_flat}.obj"
        printf '%s\t%s\t%s\t-\n' "$_mname" "$(tool_path "$_dst")" "$(tool_path "${_dst}.meta")" >> "$_spec"
        LIB_MOD_COUNT=$((LIB_MOD_COUNT + 1))
    done < "$BUILD_DIR/tmp/lib_units.list"
    pack_lib_fast "$BUILD_DIR/libobjs/${_lib}.LIB" "$_clisting" "$_spec"; echo "  built library ${_lib}.LIB"
done < "$BUILD_DIR/tmp/src_libs.list"
find_orig_exe() {
    _evar="$1" _ename="$2" _eself="$3" _expected="$4"
    if [ -n "$_eself" ]; then
        [ -f "$_eself" ] || { echo "error: $_evar does not name a file: $_eself" >&2; return 1; }
        _ssha=$(file_sha256 "$_eself"); [ "$_ssha" = "$_expected" ] || { echo "error: $_evar sha256 $_ssha != $_expected" >&2; return 1; }
        printf '%s\n' "$_eself"; return 0
    fi
    if [ -n "${ORIG_DIR:-}" ] && [ -d "$ORIG_DIR" ]; then
        find "$ORIG_DIR" -type f -iname "$_ename" 2>/dev/null > "$BUILD_DIR/tmp/find_exe.list" || true
        while IFS= read -r _cand; do
            if [ -n "$_cand" ] && [ "$(file_sha256 "$_cand")" = "$_expected" ]; then printf '%s\n' "$_cand"; return 0; fi
        done < "$BUILD_DIR/tmp/find_exe.list"
    fi
    echo "error: retail $_ename with sha256 $_expected not found (set $_evar or ORIG_DIR)" >&2; return 1
}
table_has_program() { awk -F '\t' -v col="$2" -v fields="$3" -v p="$4" '!/^#/ && NF>=fields && $col==p { f=1; exit } END { exit !f }' "$1"; }
compile_program_unit() (
    _u_idx="${1%%"$TAB"*}" _relobj="${1#*"$TAB"}"; _relobj="${_relobj%"$CR"}" _stem="${_relobj%.obj}"
    _objsin="$_cur_objsin" _dst="$_cur_ldir/o${_u_idx}.obj" _wdir="$_cur_ldir/u_${_u_idx}" _udef="$_cur_def"
    _upref="${_objsin}/"; [ "$_objsin" = "." ] && _upref=""
    case "$_stem" in lib/*) if [ "$_cur_ldef" != "-" ] && [ -n "$_cur_ldef" ]; then if [ "$_udef" = "-" ] || [ -z "$_udef" ]; then _udef="$_cur_ldef"; else _udef="$_udef $_cur_ldef"; fi; fi ;; esac
    if [ -f "$ROOT/$_objsin/${_stem}.c" ]; then
        [ "$HAS_UNIT_RECIPES" = "1" ] && select_unit_recipe "$_cur_prog" "${_upref}${_stem}.c"
        compile_c "$ROOT/$_objsin/${_stem}.c" "$_dst" "$R_CC1" "$R_CC1OS" "$R_CFLAGS" "$R_AS" "$R_ASOS" "$R_DIV" "$R_PFLAG" "$_udef" "$_cur_hinc" "$_wdir"
    elif [ -f "$ROOT/$_objsin/${_stem}.s" ]; then
        [ "$HAS_UNIT_RECIPES" = "1" ] && select_unit_recipe "$_cur_prog" "${_upref}${_stem}.s"
        assemble_s "$ROOT/$_objsin/${_stem}.s" "$_dst" "$R_AS" "$R_ASOS" "$R_CFLAGS" "$R_DIV" "$R_PFLAG" "$_udef" "$_cur_hinc" "$_wdir"
    else echo "error: missing source for $_objsin/$_stem" >&2; exit 1; fi
)
build_program() {
    _prog="$1" _exename="$2" _evar="$3" _eself="$4" _cmdfile="$5" _objsin="$6" _hdrsin="$7" _def="$8" _wantsha="$9"; shift 9
    _marker="$1" _bname="$2" _blink="$3" _blinkos="$4" _bcorder="$5" _bbwalk="$6" _outsub="$7" _ldef="$8" _fmt="$9"; shift 9; _load="${1:-}"
    if [ -n "$WANT_BUILDS" ]; then
        _want_ok=0; case " $WANT_BUILDS " in *" $_prog "*|*" $_exename "*) _want_ok=1 ;; esac
        if [ "$_want_ok" = "0" ] && [ "$_bname" != "-" ]; then case " $WANT_BUILDS " in *" $_bname "*) _want_ok=1 ;; esac; fi
        [ "$_want_ok" = "1" ] || return 0
    fi
    echo "Building $_prog ($_exename)..."
    _exe_in="" _use_assets=0 _use_stated=0
    if [ "$HAS_ASSETS" = "1" ]; then [ -r "$ROOT/$CONFIG_DIR/assets.tsv" ] || { echo "error: missing assets.tsv" >&2; exit 1; }; if table_has_program "$ROOT/$CONFIG_DIR/assets.tsv" 4 10 "$_prog"; then _use_assets=1; fi; fi
    if [ "$HAS_STATED" = "1" ]; then [ -r "$ROOT/$CONFIG_DIR/stated.tsv" ] || { echo "error: missing stated.tsv" >&2; exit 1; }; if table_has_program "$ROOT/$CONFIG_DIR/stated.tsv" 1 9 "$_prog"; then _use_stated=1; fi; fi
    if [ "$_use_assets" = "1" ] || [ "$_use_stated" = "1" ]; then _exe_in=$(find_orig_exe "$_evar" "$_exename" "$_eself" "$_wantsha"); fi
    if [ "$_use_assets" = "1" ]; then materialize_assets "$_prog" "$_exe_in" "$_fmt" "$_load"; fi
    _hinc="$(host_path "$ROOT/$_hdrsin")"; select_program_recipe "$_prog"
    _ldir="$BUILD_DIR/link_${_prog}"; rm -rf "$_ldir" && mkdir -p "$_ldir"
    awk '!/^[[:space:]]*;/ && /^[[:space:]]*include[[:space:]]+"/' "$ROOT/$_cmdfile" | sed -e 's/.*include[[:space:]]*"\([^"]*\)".*/\1/' -e 's/\r$//' > "$_ldir/includes.list"
    awk 'NF { printf "%d\t%s\n", n++, $0 }' "$_ldir/includes.list" > "$_ldir/units.list"
    _oi=$(wc -l < "$_ldir/units.list" | tr -d ' \r\n')
    _cur_prog="$_prog" _cur_ldir="$_ldir" _cur_objsin="$_objsin" _cur_hinc="$_hinc" _cur_def="$_def" _cur_ldef="$_ldef"
    run_parallel_jobs "$JOBS" "$_ldir/units.list" compile_program_unit
    : > "$_ldir/all.meta"; : > "$_ldir/inc.meta"; _k=0
    while [ "$_k" -lt "$_oi" ]; do
        cat "$_ldir/o${_k}.obj.meta" >> "$_ldir/all.meta"
        awk -v idx="$_k" '{ print idx "\t" $0 }' "$_ldir/o${_k}.obj.meta" >> "$_ldir/inc.meta"
        _k=$((_k + 1))
    done
    for _spec in "$BUILD_DIR"/libobjs/*.spec; do
        [ -f "$_spec" ] || continue
        while IFS="$TAB" read -r _ms _mo _mm _me; do
            if [ -n "$_mm" ] && [ -f "$_mm" ] && awk -F '\t' '$1=="EXP" && $2=="XDEF" { f=1; exit } END { exit !f }' "$_mm"; then cat "$_mm" >> "$_ldir/all.meta"; fi
        done < "$_spec"
    done
    : > "$_ldir/ob_idx.list"
    if [ -n "$_bcorder" ] && [ "$_bbwalk" = "0" ]; then
        emit_per_object_bss "$_prog" "$_ldir/inc.meta" "$_ldir" "$_bcorder" > "$_ldir/ob_idx.list"
        while IFS= read -r _ob; do if [ -n "$_ob" ]; then ( cd "$_ldir" && run_tool "$R_ASOS" "$R_AS" -q -G8 "ob${_ob}.s" -o "ob${_ob}.obj" ); fi; done < "$_ldir/ob_idx.list"
    fi
    awk '!/^[[:space:]]*;/ && !/^[[:space:]]*$/ && !/^[[:space:]]*(include|inclib|regs)[[:space:]]/ { gsub(/\r/, ""); printf "%s\r\n", $0 }' "$ROOT/$_cmdfile" > "$_ldir/link.lnk"
    _k=0
    while [ "$_k" -lt "$_oi" ]; do
        printf '\tinclude\t"o%d.obj"\r\n' "$_k" >> "$_ldir/link.lnk"
        if grep -qx "$_k" "$_ldir/ob_idx.list" 2>/dev/null; then printf '\tinclude\t"ob%d.obj"\r\n' "$_k" >> "$_ldir/link.lnk"; fi
        _k=$((_k + 1))
    done
    _has_order=0
    if [ -n "$_bcorder" ]; then
        emit_order_sbss_bss "$_prog" "$_ldir/all.meta" "$_ldir/inc.meta" "$_ldir/order.s" "$_bbwalk" "$_bcorder"
        if [ -s "$_ldir/order.s" ]; then
            _has_order=1
            ( cd "$_ldir" && run_tool "$R_ASOS" "$R_AS" -q -G8 "order.s" -o "order_def.obj" && printf '\t.extern __commons_order,4\r\n' > "ref.s" && run_tool "$R_ASOS" "$R_AS" -q -G8 "ref.s" -o "order.obj" && printf 'COMMONS\t%s\t-\tD\t__commons_order\n' "$(tool_path "$_ldir/order_def.obj")" > "order.spec" && pack_lib_fast "order.lib" "plain" "order.spec" )
            printf '\tinclude\t"order.obj"\r\n' >> "$_ldir/link.lnk"
        fi
    fi
    _li=0 _kit_libs=0 _stated_mods=0 _stated_bytes=0
    awk '!/^[[:space:]]*;/ && /^[[:space:]]*inclib[[:space:]]+"/' "$ROOT/$_cmdfile" | sed -e 's/.*inclib[[:space:]]*"\([^"]*\)".*/\1/' -e 's/\r$//' > "$_ldir/inclibs.list"
    while IFS= read -r _rellib; do
        [ -n "$_rellib" ] || continue; _lfile=$(basename "$_rellib" | tr '[:lower:]' '[:upper:]') _lname="${_lfile%.LIB}"
        if [ "$BUILD_MODE" = "full-source" ] || [ -f "$BUILD_DIR/libobjs/$_lfile" ]; then cp "$BUILD_DIR/libobjs/$_lfile" "$_ldir/l${_li}.lib"
        else
            _lrow=$(awk -F '\t' -v l="$_lname" '!/^#/ && $1==l && $7=="-" { gsub(/\r/, ""); print $3 "\t" $4 "\t" $5; exit }' "$ROOT/$CONFIG_DIR/libraries.tsv")
            _kfile=$(printf '%s\n' "$_lrow" | cut -f1) _ksha=$(printf '%s\n' "$_lrow" | cut -f2) _klist=$(printf '%s\n' "$_lrow" | cut -f3)
            _kpath=$(find_kit_lib "$_kfile" "$_ksha"); _kit_libs=$((_kit_libs + 1))
            cp "$_kpath" "$_ldir/l${_li}.lib"
        fi
        printf '\tinclib\t"l%d.lib"\r\n' "$_li" >> "$_ldir/link.lnk"; _li=$((_li + 1))
    done < "$_ldir/inclibs.list"
    if [ "$_has_order" = "1" ]; then printf '\tinclib\t"order.lib"\r\n' >> "$_ldir/link.lnk"; fi
    awk '!/^[[:space:]]*;/ && /^[[:space:]]*regs[[:space:]]/ { gsub(/\r/, ""); printf "%s\r\n", $0 }' "$ROOT/$_cmdfile" >> "$_ldir/link.lnk"
    ( cd "$_ldir" && if ! run_tool "$_blinkos" "$_blink" /c /m /n 1024 "@link.lnk,out.cpe,out.sym,out.map" > "psylink.log" 2>&1; then cat "psylink.log" >&2; exit 1; fi )
    _outpath="$BUILD_DIR/out/${_outsub:+${_outsub}/}$_exename"; mkdir -p "$(dirname "$_outpath")"
    cpe_to_exe_fast "$_ldir/out.cpe" "$_outpath" "$_marker" "$_fmt"
    _gotsha=$(file_sha256 "$_outpath")
    [ "$_gotsha" = "$_wantsha" ] || { echo "error: $_prog ($_exename) sha256 mismatch: got $_gotsha, expected $_wantsha" >&2; exit 1; }
    _exesz=$(wc -c < "$_outpath" | tr -d ' \r\n')
    echo "  $_prog ($_exename): $_gotsha OK ($_oi units + $LIB_MOD_COUNT library units; $_kit_libs kit libraries; $_stated_mods stated, $_stated_bytes/$_exesz bytes)"
    VERIFIED=$((VERIFIED + 1))
}
VERIFIED=0
while IFS="$TAB" read -r _p_prog _p_exe _p_evar _p_cmd _p_objs _p_hdrs _p_def _p_sha _p_marker _p_bname _p_linkid _p_corder _p_bwalk _p_outsub _p_ldef _p_fmt _p_load; do
    case "$_p_prog" in ''|'#'*|program) continue ;; esac
    _p_load="${_p_load%"$CR"}"
    eval "_p_eself=\"\${${_p_evar}:-}\""
    [ "$_p_marker" = "-" ] && _p_marker=""; [ "$_p_corder" = "-" ] && _p_corder=""; [ "$_p_outsub" = "-" ] && _p_outsub=""; [ "$_p_load" = "-" ] && _p_load=""
    if [ "$_p_linkid" = "-" ]; then _p_link="$T_LINK"; _p_linkos="$T_LINK_OS"
    else eval "_p_link=\"\$TOOL_${_p_linkid}\"; _p_linkos=\"\$TOOLOS_${_p_linkid}\""; fi
    build_program "$_p_prog" "$_p_exe" "$_p_evar" "$_p_eself" "$_p_cmd" "$_p_objs" "$_p_hdrs" "$_p_def" "$_p_sha" "$_p_marker" "$_p_bname" "$_p_link" "$_p_linkos" "$_p_corder" "$_p_bwalk" "$_p_outsub" "$_p_ldef" "$_p_fmt" "$_p_load"
done < "$ROOT/$CONFIG_DIR/link/programs.tsv"
[ "$VERIFIED" -gt 0 ] || { echo "error: no matching program selected ($WANT_BUILDS)" >&2; exit 1; }
echo "Verified $VERIFIED executable(s) cleanly."

if [ -n "$REPORT_DIR" ]; then
    if [ "$VERIFIED" -eq 3 ]; then
        for _repstem in 'SCUS_941.80' 'SLPM_860.20' 'SCES_008.99'; do
            _rep="$CONFIG_DIR/reports/${_repstem}.json"
            if [ -f "$_rep" ]; then
                mkdir -p "$REPORT_DIR"
                cp "$_rep" "$REPORT_DIR/${_repstem}.json"
                echo "  committed report: $REPORT_DIR/${_repstem}.json"
            fi
        done
    else
        echo "  committed reports not copied: only $VERIFIED of 3 executables verified"
    fi
fi
