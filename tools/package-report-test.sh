#!/bin/sh
# Offline only. A fake public DSN tests parsing but the probe never calls send.
set -eu
cd "$(dirname "$0")/.."
work=$(mktemp -d "${TMPDIR:-/var/tmp}/obhd-report.XXXXXXXX")
trap 'rm -rf "$work"' EXIT
export XDG_STATE_HOME="$work/private"
cat >"$work/check.cpp" <<'CPP'
#include "desktop-report.hpp"
#include <cassert>
#include <string>
int main(int argc,char **argv){
 assert(!crash::configure("https://example.com"));
 assert(!crash::configure("https://00000000000000000000000000000000@x.ingest.sentry.io.invalid/1"));
 assert(crash::configure(OPENBHD_SENTRY_DSN));
 crash::start();
 if(argc==2&&std::string(argv[1])=="record"){
    assert(!crash::pending());
    crash::record(2);
    return 0;
 }
 if(argc==2){
    assert(!crash::pending()&&crash::payload().empty());
    return 0;
 }
 assert(crash::pending());
 auto data=crash::payload();
 assert(data.find("OpenBHD editor")!=std::string::npos&&data.find("abort")!=std::string::npos);
 assert(data.find('/')==std::string::npos&&data.find("sentry_key")==std::string::npos);
 crash::discard();
 assert(!crash::pending()&&crash::payload().empty());
}
CPP
dsn='-DOPENBHD_SENTRY_DSN="https://00000000000000000000000000000000@o0.ingest.de.sentry.io/0"'
g++ -std=c++17 -Wall -Wextra -Isrc "$dsn" "$work/check.cpp" -lcurl -o "$work/check"
g++ -std=c++17 -Wall -Wextra "$dsn" $(pkg-config --cflags sdl3) -c src/desktop.cpp -o "$work/reporter.o"
unset OPENBHD_CRASH_REPORTS
"$work/check" record
test ! -e "$XDG_STATE_HOME/OpenBHD/editor.fault"
export OPENBHD_CRASH_REPORTS=1
"$work/check" record
test "$(stat -c '%a-%s' "$XDG_STATE_HOME/OpenBHD/editor.fault")" = 600-1
OPENBHD_CRASH_REPORTS=0 "$work/check" skipped
"$work/check"
"$work/check" cleared
echo "Offline report consent, filtering and discard passed"
