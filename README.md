# syshell
sy·shell is a system shell for scripting and interactive use, positioned
between traditional shells such as bash, zsh or fish and general-purpose
languages like Python and Go.

[Tutorial](https://syshell.org/tutorial/intro.html) [Comparison](https://syshell.org/tutorial/compare.html) [Install](https://syshell.org/dev-builds/)

```
$tag := git describe --tags --abbrev=0
tar -czf release-$tag.tar.gz src/
```

## Background
Shells like **bash** and **zsh** carry a burden of backward compatibility rooted
in POSIX. Over the years they've added things like lists and maps support but
the syntax is tricky to use that their usage is often
[restricted](https://google.github.io/styleguide/shellguide.html#arrays). 

In general, the bash scripts are seen as suitable to be used for small
utilities or simple wrapper scripts. From Google's style guide:

> - If you’re mostly calling other utilities and are doing relatively little
>   data manipulation, shell is an acceptable choice for the task.
> - If you are writing a script that is more than 100 lines long, or that uses
>   non-straightforward control flow logic, you should rewrite it in a more
>   structured language now. Bear in mind that scripts grow. Rewrite your
>   script early to avoid a more time-consuming rewrite at a later date.

Yet, it is still widely used.

The **fish** shell fixed some of the problems, but ultimately didn't add any
new functionality — there's nothing that can be done in fish that can't be done
in bash with comparable effort. Hence, it's not worth migrating to for many
people.

The next wave of shells, like **elvish**, **oils**, and **nushell**, generally
added better support for formats like JSON and improved on many of these
problems. Using these shells for scripting is an upgrade over bash. Some aspects
can be improved though, for example nushell have complex rules for
output/returned values that are different for external programs and functions.


## About Language
* **Structured data**. JSON, CSV, and other formats can be parsed, created and
  modified directly, without piping through `jq` or `awk`.
* **No expansion phase**. Unlike POSIX shells, `mkdir $name` never accidentally
  expands into multiple arguments. Expansion is explicit: `mkdir $names...`.
* **Rich types** to work with dates, versions, IPs.
* **Native subcommands**. Multi-word function names (`fn git commit { ... }`)
  make `git`/`kubectl`-style subcommands easy to define.
* **Strict, statically checked scoping**. Functions have true local variables,
  variable usage is checked before execution.
* **Pattern matching** for strings and lists.


## About Runtime
* **Fast**: handle CSV at 1GB/s per core.
* **Cross platform**: supports Linux, macOS, FreeBSD.
* **Small footprint**: <2MB, similar to bash.
* **No 3rd party dependencies**, only libc; can be compiled statically.


## What Makes syshell Unique?
### Formatters
[Formatters](https://syshell.org/tutorial/intro.html#formatters-the-pair)
are a way to convert to and from a specific format. Syntactically, they are
part of a primary expression, so it's really convenient to use:

```
print $env.PATH:colons[0]
```

`:colons` is a formatter that splits a colon separated string into a list of
strings, similar to `os.environ['PATH'].split(':')[0]` in Python. There are
[many](https://syshell.org/formatters.html) builtin formatters.

### Value Semantics and Pipes
Most of the types in syshell have value semantics, this includes lists and
maps:

```
$x := { name: "first" }
$y := $x
$y.name = "second"
# $x.name is still "first", while $y.name is "second"
```

This value semantics is very useful for language that naturally gets
a lot of concurrency from pipelines, background jobs or callbacks — value
semantics guarantees that all passed function arguments will not be
changed by a called function:

```
$y := { total: 1 }

fn add-total $arg {
    >> for $input {
        $input.total += $arg.total
        put $input
    }
}

# with shared references $input and $arg would alias

put $y $y $y | add-total $y
# => { total: 2 }
# => { total: 2 }
# => { total: 2 }
```
    
The same is true for pipes: once a value is sent over a pipe, modifying it on
either side of the pipe won't change it on the other. Internally, it is done
with reference counting and either copy-on-write or persistent data structures.

### Pipe Semantics
Pipes in syshell have the same semantics for built-ins, user functions and
external programs — it's a stream of values, built-ins and user functions
values can use any types, while external programs are treated as if they
were a stream of lines:

```
$num := 0
dmesg | for $line {
    put "$num: $line"
    $num += 1
}
put "$num lines in total"
```

This also works seamlessly even when functions and external programs mixed
together:

```
fn add-copyright $file {
    put "// Copyright (c) 1970 Authors"
        "// See license.txt for terms"
        ""
    cat $file
}

add-copyright main.go > main.go.new
```

The similar code would work in bash, but it won't work in nushell.

### Syntax
The syntax is an LL(2) grammar, which means it's straightforward to parse and
also to comprehend. Variables are both declared and used with `$`. Where
possible, syntax has been streamlined.


### Callbacks
Any function or external program can be 'wrapped' to be called later, possibly 
with some extra arguments.

```
fn build $cc {
    run $cc -c -o core.o core.c
    run $cc -c -o main.o main.c
    run $cc core.o main.o -o main
}
$release := wrap gcc -Wall -O3 -flto=auto
build $release
```

## Status
Alpha Release

## License
LGPLv3

## Next Steps
Read the
[tutorial](https://syshell.org/tutorial/intro.html),
[install](https://syshell.org/dev-builds/) or
[build from source](src/c/README.md).
