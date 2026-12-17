:title: Command Calls
:topic: commands
:prev: tutorial/examples.rst
:next: topic/accessors.rst

.. role:: topic

.. role:: word

.. role:: sym

.. role:: builtin

Commands
========

.. container:: explain-table
   :class: examples-table

  .. list-table::
     :widths: 40 60

     * - this is a command
       - ``curl -s https://syshell.org/``

     * - use ``""`` to pass arguments with spaces or other special characters
       - ``mkdir "New Folder"``

     * - commands can span multiple lines, if indented. No need for
         backslashes. Comment with ``#``
       - .. code::

            find /usr/lib64
                -type f      # ignore links
                -maxdepth 1  # skip subdirectories
                -name "lib*"

Commands vs. Expressions Syntax
-------------------------------

To determine whether it is a call or an expression, parser checks the leftmost
symbols:

* it's an expression, if:
  * it's :word:`true`, :word:`false`, or :word:`null`
  * it starts with a digit
  * it starts with one of these symbols:
    :sym:`$` :sym:`"` :sym:`'` :sym:`[` :sym:`(` :sym:`{`.
  * it starts with one of the unary operators: :sym:`-` :sym:`!` :sym:`+`
* otherwise, it's a command

This rules are consistent for standalone calls, calls done inside the assign
operator, or calls done inside parens:

.. container:: full-width-table

  .. list-table::
     :header-rows: 1
     :widths: 24 38 38

     * - standalone call
       - call in assign
       - inline call

     * - ``put 1``
       - ``$one := put 1``
       - ``print (put 1)``

     * - ``/bin/echo 1``
       - ``$one := /bin/echo 1``
       - ``print (/bin/echo 1)``

     * - ``~/bin/go version``
       - ``$vsn := ~/bin/go version``
       - ``print (~/bin/go version)``

     * - ``./script.sy``
       - ``$res := ./script.sy``
       - ``print (./script.sy)``

  .. list-table::
     :header-rows: 1
     :widths: 24 38 38

     * - standalone expr
       - expr in assign
       - inline expr

     * - N/A
       - ``$two := 1 + 1``
       - ``print (1 + 1)``

     * - N/A
       - ``$map := {a: 1} + {b: 2}``
       - ``print ({a: 1} + {b: 2})``

     * - N/A
       - ``$list := [1] + [2, 3]``
       - ``print ([1] + [2, 3])``

     * - N/A
       - ``$two := (put 10)/5``
       - ``print ((put 10)/5)``

     * - N/A
       - ``$msg := "Hi " + "there"``
       - ``print ("hi " + "there")``

     * - N/A
       - ``$msg := 'Hi ' + 'there'``
       - ``print ('hi ' + 'there')``

     * - N/A
       - ``$three := $one + $two``
       - ``print ($one + $two)``

A few command start with a digit (e.g. ``7z`` or ``9p``), in this case
use ``run`` syntax with quoted command name:

.. container:: explain-table
   :class: examples-table

  .. list-table::
     :widths: 40 60

     * - extract a 7z archive
       - .. code::

            run "7z" e archive.7z

     * - run a command, stored in a variable
       - .. code::

            $python := "/usr/bin/python"
            run $python --version

     * - execute a command based on extension
       - .. code::

            fn exec-script $script $args... {
                $interp := {
                    py: "python",
                    sh: "bash",
                    sy: "sy",
                }
                $ext := $script:dots[-1]
                if $ext not in $interp {
                    panic "unknown extension $ext"
                }
                run $interp[$ext] $script $args...
            }

Argument Syntax
---------------

There are two types of arguments:

* **bareword** is usually a plain string, e.g. ``mv file.jpg file.jpeg``
  has two barewords: ``file.jpg`` and ``file.jpeg``.
* **primary expression** is an expression without binary and unary operations,
  e.g. ``mv $op.from $op.dst`` has two primary expressions, both are variables
  with a key accessor :sym:`.`.

Similarly to commands vs. expressions, to distinguish barewords vs. primary
parser checks the left most symbols:

* it's a primary expression, if:
  * it's :word:`true`, :word:`false`, or :word:`null`
  * it starts with a digit, or :sym:`+` or :sym:`-` following a digit.
  * it starts with one of these symbols:
    :sym:`$` :sym:`"` :sym:`'` :sym:`[` :sym:`(` :sym:`{`.
* otherwise, it's a bareword.

``time!`` Modifier
------------------

:builtin:`time!` executes a provided command and reports execution statistics:

* ``real`` time taken to execute the command.
* ``userCPU`` is how much CPU time was spent by the command, it can be bigger
  than ``real``, if command used multiple CPUs.
* ``systemCPU`` is how much CPU time was spend by the OS kernel.
* ``execs`` is how many external programs were started.

``time`` outputs a map with this fields to the output stream:

.. code::

    >> time! sleep 1
    { real: 1.008347:s, userCPU: 2.724:ms, systemCPU: 3.652:ms, execs: 1 }

This output can be captured in a standard assignment:

.. code::

    >> $a, $b, $time := time! put 1 2
    >> print A=$a B=$b time=$time
    A=1 B=2 time={ real: 21.32:µs, userCPU: 0:s, systemCPU: 0:s, execs: 0 }
    >> put $time.real
    21.32:µs

``hold!`` and ``holderr!`` Modifiers
------------------------------------

:builtin:`hold!` buffers both output and error streams together until the
command is complete. The buffered data is discarded, if the command succeeds,
or printed to the error stream, if the command fails. This is useful to
declutter command output, but still preserve the ability to debug. For example,
if ``make build`` succeeds, there will be no output, but if it fails, all the
output would be shown:

.. code::

    hold! make build

:builtin:`holderr!` is like :builtin:`hold!` but only buffers the error stream.

.. code::

    $response := holderr! curl --verbose $url | from json

Here, ``curl``'s stderr is buffered and only shown if ``curl`` fails.

``ignore!`` Modifier
--------------------

:builtin:`ignore!` executes a provided command, while the error stream is discarded
(redirected to ``/dev/null`` for external commands) and all errors are silenced.

.. code::

    $lines... := ignore! cat maybe-exists.txt

``$lines`` will be ``[]``, if file doesn't exist, otherwise it will contain a
list of its lines.

``merge!`` Modifier
-------------------

:builtin:`merge!` redirects the error stream into the output stream.


``mute!`` Modifier
------------------

:builtin:`mute!` executes a provided command, while discarding both output and
error streams:

.. code::

    mute! apt update

It does not, however, silence errors: in the example above, if ``apt update``
exits with a non-zero exit code, it will cause a panic.

:builtin:`noout!` and :builtin:`noerr!` are more granular than ``mute!``:
``noout!`` discards the output stream, while ``noerr!`` discards the error
stream.

``toerr!`` Modifier
-------------------

:builtin:``toerr!`` redirects the command's output stream to the error stream.

``try!`` Modifier
-----------------

:builtin:`try!` executes a provided command, captures its error or exit code,
and appends to the output stream after the command output:

.. code::

    $lines..., $err := try! cat counter.txt
    if $err != null {
        print 0 > counter.txt
        $lines = ["0"]
    }

It's guaranteed that, if no error occurred or if an external program exited
with 0 exit code, the captured error will be :word:`null`.

``ok?`` and ``fails?`` Modifiers
--------------------------------

:builtin:`ok?` and :builtin:`fails?` both execute a provided command, discard
its output and error streams, and examine exit code: ``ok?`` return true, when
command succeeds, otherwise it returns false, ``fails?`` returns the opposite.

.. code::

    if (fails? clang -v) {
        panic "clang is not installed"
    }

``wrap`` and ``defer``
----------------------

Instead of running a command immediately, it's possible to 'box' or 'wrap' and
run this command later when necessary or when the current function exits. Check
out :word:`wrap` and :word:`defer` for that.

Grammar
-------

.. code::

    <command>
        = <commandMode> # first symbols must comply with the rules above
        | run   <commandMode>
        | defer <commandMode>
        | wrap  <commandMode>

    <commandMode>
        = <commandName> <args>*
        | ignore! <commandMode>
        | merge!  <commandMode>
        | mute!   <commandMode>
        | noerr!  <commandMode>
        | noout!  <commandMode>
        | time!   <commandMode>
        | try!    <commandMode>
        | ok?     <commandMode>
        | fails?  <commandMode>

See Also
--------

* :word:`defer`
* :word:`run`
* :word:`wrap`
