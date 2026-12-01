#!/usr/bin/env bash
# Format all languages. Usage: ./format.sh [cpp|csharp|haskell|all] [--check]
# --check verifies formatting without changing files (for CI).
set -euo pipefail
root="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
usage() { echo "usage: $0 [cpp|csharp|haskell|all] [--check]" >&2; exit 2; }
# One optional language and an optional --check, in any order. Anything else is an error: a typo
# such as `--chek` must not fall through and reformat files in place.
lang=""; check=0
for a in "$@"; do
  case "$a" in
    --check) check=1 ;;
    cpp|csharp|haskell|all) [[ -z "$lang" ]] || usage; lang="$a" ;;
    *) usage ;;
  esac
done
lang="${lang:-all}"

# Windows: git hooks and fresh git-bash shells have no VS environment, so fall back to the
# clang-format that ships with Visual Studio (same lookup as scripts/env.ps1).
if ! command -v clang-format >/dev/null 2>&1; then
  vswhere="/c/Program Files (x86)/Microsoft Visual Studio/Installer/vswhere.exe"
  if [[ -x "$vswhere" ]]; then
    vs_path="$("$vswhere" -latest -products '*' -property installationPath | tr -d '\r')"
    llvm_bin="$(cygpath -u "$vs_path" 2>/dev/null)/VC/Tools/Llvm/x64/bin"
    [[ -x "$llvm_bin/clang-format.exe" ]] && export PATH="$llvm_bin:$PATH"
  fi
fi

fmt_cpp() {
  cd "$root/cpp"
  mapfile -t files < <(git ls-files '*.cpp' '*.hpp' '*.h' '*.cc')
  (( ${#files[@]} )) || return 0
  if (( check )); then clang-format --dry-run --Werror "${files[@]}"; else clang-format -i "${files[@]}"; fi
}
fmt_csharp() {
  cd "$root/csharp"
  local extra=(--no-restore); (( check )) && extra+=(--verify-no-changes)
  dotnet format whitespace SimLangLab.sln "${extra[@]}"
  dotnet format style SimLangLab.sln "${extra[@]}"
}
fmt_haskell() {
  cd "$root/haskell"
  mapfile -t files < <(git ls-files '*.hs')
  (( ${#files[@]} )) || return 0
  if (( check )); then fourmolu --mode check "${files[@]}"; else fourmolu --mode inplace "${files[@]}"; fi
}

case "$lang" in
  cpp) fmt_cpp ;; csharp) fmt_csharp ;; haskell) fmt_haskell ;;
  all) (fmt_cpp); (fmt_csharp); (fmt_haskell) ;;
  *) usage ;;
esac
