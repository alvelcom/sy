# gen.sh accepts a package name and list of C C test file (*_test.c).
# It then finds all functions whose name starts with 'Test' in this files and
# creates a runner code in the main function.

set -euo pipefail

pkg="$1"
shift

find() {
    [[ $# > 0 ]] && sed -nE 's/^void[[:space:]]*(Test.*)\([[:space:]]*\).*/\1/p' "$@"
}

cat <<-ENDQUOTE
#include "testing/runner.h"

$(printf "void %s();\n" unused $(find "$@"))

const char *package = "${pkg}";

int main(int argc, char *argv[argc]) {
    testSpec ts[] = {
ENDQUOTE

for src; do
    for func in $(find "$src"); do
        printf "%8s{%-30s %-30s %s},\n" \
            ""                          \
            "S(\"$src\"),"              \
            "S(\"$func\"),"             \
            "$func"
    done
done

cat <<-ENDQUOTE
        {}
    };
    return RunTestSpecs(argc, argv, ts);
}
ENDQUOTE
