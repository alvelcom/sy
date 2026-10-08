.. role:: topic

.. role:: word

.. role:: sym

..
    The idea of this section is to demo the syntax, but do so in a way that
    reader can pick up main language ideas without being overwhelmed or bored.
    Striking the right balance is hard.

    This is targeted for experienced people, therefore the concepts that exist
    in other languages can be glanced over without much explanation, while new
    concepts and oddities should be properly paced --- ideally 1-2 per example.

    I'm really trying to avoid fake syntax demo, instead focus on somewhat more
    real live examples, so that if syntax is unclear for a reader, they can use
    common sense to figure it out. Hence, it's not written in the densest
    manner, probably a bit more sparse than 'idiomatic' code (I don't want to
    have non idiomatic code on my front page).


Release Script
~~~~~~~~~~~~~~

.. container:: explain-table

  .. list-table::
     :widths: 40 60

     * - ``:=`` declares a new variable
       - .. code::

            $tag := git describe --tags --abbrev=0

     * - the end of the ``tar`` command is determined by indent
       - .. code::

            tar -czv
                -f "release-$tag.tar.gz"
                --exclude "*.o"
                --exclude "*.so"
                src/


Disk Space Check
~~~~~~~~~~~~~~~~

.. container:: explain-table

  .. list-table::
     :widths: 40 60

     * -
       - .. code::

            $threshold   := 0.8
            $targetMount := "/"

     * - discard the first line of the ``df`` output, set the second line to
         ``$line``
       - ``_, $line := df -k $targetMount``

     * - split the line using ``:columns`` formatter, which splits by spaces
         ``awk``-style
       - ``$stat := $line:columns``

     * - ``:int`` converts a string to an integer
       - .. code::

            $used, $total := $stat[2]:int, $stat[1]:int

     * - use any expressions inside ``{}`` in strings
       - .. code::
         
            if $used/$total > $threshold {
                $toFree := $used - $total*$threshold

                print "$targetMount usage is too high"
                print "Target is {$threshold * 100}%"
                print "Please free $toFree KB"
                exit 1
            } else {
                print OK
            }

  .. container:: table-comment

    ``:columns``, ``:int`` and ``:json`` are called formatters, they parse a
    string from a specified format to a syshell type. There are lots of
    built-in formatters that cover many scripting needs.

Send a Slack Message
~~~~~~~~~~~~~~~~~~~~

.. container:: explain-table

  .. list-table::
     :widths: 40 60

     * -
       - .. code::

            $token := "xx-secret-token-yy"
            $channelID := "C123"
            $msg := "test message"

            $payload := {
                channel: $channelID,
                text:    $msg,
            }

     * - ``@json`` is also a formatter, but it's doing reverse of ``:json``.
         ``$payload@json`` convert a syshell object (a map in this case) to a
         JSON string.
       - .. code::

            $response := curl -s -X POST
                -H "Authorization: Bearer $token"
                -H "Content-Type: application/json"
                -d $payload@json
                https://slack.com/api/chat.postMessage
              | from json

     * - ``panic`` stops current function and starts propagating an error. If
         no one handles this error, syshell will print it along with
         a stack trace.
       - .. code::

            if !$response.ok {
                # when "ok" is false, slack response
                # must contain an "error" field
                panic "slack error:" $response.error
            }

  .. container:: table-comment

    ``@json`` are ``@csv`` are also formatters, ``@json`` converts from a
    syshell type to a string in a specified format, ``@json`` is a reverse
    of ``:json``. Formatters always come in pairs.

Indent a File
~~~~~~~~~~~~~

.. container:: explain-table

  .. list-table::
     :widths: 40 60

     * - ``for`` processess input line-by-line
       - .. code::

            cat a-file.txt
                | for $line { print "  $line" }

  .. container:: table-comment

    syshell works with external program's output as if they were a stream of
    lines.

Wait for an Event
~~~~~~~~~~~~~~~~~~

.. container:: explain-table

  .. list-table::
     :widths: 40 60

     * - Same as ``cat``, just interactive.
       - ``tail -f access.log``

     * - ``in`` works like in python.
       - .. code::
            :class: indent-2

            | for $req {
                if "/honeypot" in $req {
                  break
                }
            }

  .. container:: table-comment
    
    ``for`` consumes items or lines as they come, once there's a line with
    "``/honeypot``" inside, ``break`` will stop to the loop, and ``tail -f``
    will quit.
     

Countries Stats
~~~~~~~~~~~~~~~

Given a CSV file with cities stats like below, compute how many 1M+ population
cities each country has::

    >> head -4 cities.csv
    "city","lat","lng","country","iso2","population"
    "Tokyo","35.6897","139.6922","Japan","JP","37732000"
    "Jakarta","-6.1750","106.8275","Indonesia","ID","33756000"
    "Delhi","28.6100","77.2300","India","IN","32226000"

.. container:: explain-table

  .. list-table::
     :widths: 40 60

     * -
       - ``$countries := {}``

     * - For each CSV record, create a map and send it over a pipe to 
         a ``for`` loop.
       - .. code::

            from csv < cities.csv
              | for $city { 
                  if $city.population:float > 1000000 { 
                    $countries[$city.country] += 1
                  }
              }
     * -
       - ``put $countries``

    
  .. container:: table-comment
    
     Pipes in syshell can transport typed values without serialization
     overhead.

Disk Space Check Function
~~~~~~~~~~~~~~~~~~~~~~~~~

.. container:: explain-table

  .. list-table::
     :widths: 40 60

     * - Function ``check-space`` must have exactly one argument, which will be
         assigned to ``$mount``.
       - .. code::

            fn check-space $mount {
                _, $line := df -k $mount
                $stat := $line:columns
                $used, $total := $stat[2]:int, $stat[1]:int

     * - ``put`` adds typed value to the output stream.
       - .. code::
            :class: indent-4

            put ($used / $total > 0.8)
            put ($total - $used)
     * -
       - ``}``

     * - ``$rootOK`` is a boolean, ``$left`` is an integer.
       - ``$rootOK, $left := check-space /``

  .. container:: table-comment

     ``put`` adds its arguments to the output stream as is, while ``print``
     converts arguments to strings and may output multiple lines, if arguments
     have ``\n`` in them.


Build Function 
~~~~~~~~~~~~~~

.. container:: explain-table

  .. list-table::
     :widths: 40 60

     * -
       - .. code::

            # build source files into executables and
            # shared libraries
            fn build

     * - List function options and they will be set to specified variables
       - .. code::
            :class: indent-4
                
            -C           $directory
            -t|--target  $arch
            -o|--output  $destination

     * - Validate that supplied parameters have a correct type
       - .. code::
            :class: indent-4

            -j|--jobs    (int)$jobs
            -v|--verbose (bool)$verbose
            -f|--force   (bool)$forceRebuild

     * - 
       - .. code::
            :class: indent-4

            $name

     * -
       - .. code::

            {
                # implementation
            }
