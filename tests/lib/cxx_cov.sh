#!/usr/bin/env bash
# The llvm-cov export and report steps of the C++ coverage scripts. Both the headless run and
# the live-dock capture go through here, so the two numbers they print cover the same files.

# Write the llvm-cov JSON export to stdout.
#
#   cxx_cov_export <coverage-build-dir> <profdata> [extra-binary...]
#
# The object set is the instrumented test binaries CMake listed in cov_targets.txt, plus any
# extra binaries. Returns 2 if there is no list or none of its binaries was built.
cxx_cov_export() {
    local cov="$1" profdata="$2"
    shift 2
    local targets="$cov/cov_targets.txt" name b
    local bins=() objs=()

    if [ ! -f "$targets" ]; then
        echo "cov_targets.txt missing in $cov -- reconfigure with -DLATTE_COVERAGE=ON" >&2
        return 2
    fi
    while IFS= read -r name; do
        if [ -n "$name" ] && [ -x "$cov/bin/$name" ]; then
            bins+=("$cov/bin/$name")
        fi
    done < "$targets"
    if [ "${#bins[@]}" -eq 0 ]; then
        echo "no instrumented test binaries found in $cov/bin" >&2
        return 2
    fi
    for b in "$@" "${bins[@]:1}"; do
        objs+=("-object=$b")
    done

    # Drop *test.cpp driver files (incl. covselftest.cpp) but KEEP production sources and the
    # covself.cpp fixture, so verify_harness.py can see the self-test file.
    llvm-cov export -instr-profile="$profdata" -format=text \
        "${bins[0]}" "${objs[@]}" \
        -ignore-filename-regex='(^/usr/|/Qt6/|/KF6|/tests/.*test\.cpp$|_autogen/|moc_|/build-coverage/)'
}

# Turn an export into the coverage JSON the ratchet reads, keyed by repo-relative path.
#
#   cxx_cov_report <repo-root> <export-json> <report-json>
cxx_cov_report() {
    python3 "$1/tests/coverage/cxx_report.py" --export "$2" --json-out "$3" --repo-root "$1"
}
