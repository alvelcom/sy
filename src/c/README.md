# Sy in C

## About the Project
Original prototype was written in Go, but it was hard to match even AWK in
throughput performance, so it was redone in C. A lot of research effort went
into figuring out how values can be represented and how pipes and
redirects can work (a) efficiently and (b) the same way for user functions and
external programs.

The project is also meant to produce an embeddable library with a stable ABI,
so the language can be used inside other software, like Lua. Once ABI is
settled, it should be possible to use it from Rust, C++ or Zig, but also port
it to this languages.

It's written in C23 with the use of `defer` keyword and some GCC extensions. It
can also be compiled with Clang 22+. 

## Bootstrapping

GCC 15 or later is required for build as well as GNU Make and GNU Sed.

    make sy

produces binary `sy` in the local directory. Copy this binary to your PATH or
run `./sy` from here. It is also recommended to
[install carapace](https://github.com/carapace-sh/carapace-bin/releases)
or fish for external programs autocomplete.

## Build

A normal build is done with `./b.sy`:


    ./b.sy --help  # b.sy has lots of options
    ./b.sy         # to build a debug version
    ./b.sy release # to build a release version
