:title: for
:word: for

.. role:: word

.. role:: sym

.. role:: topic


for
===

iterate over items or stream of items

.. code::

    <for>  = for [<decl>[, <decl>]] [in <expr>] <body>
    <body> = { <statements> }
           | if <expr> <body> 
           | [pass]
           | <command>

Input
-----

``for`` is very versatile and can work in two input modes:

* ``for-in``, when a list, a map or any other container is specified, for
  example ``for $i in [1, 2, 3] {}``.
* ``stream-for``, ``for`` consumes input stream of items, e.g 
  ``put 1 2 3 | for $i {}`` will be called 3 times.

``for`` defines a new variable or reuses an existing one, if it's already
present in the parent scope. This is somewhat consistent with :sym:`:=`
behavior, except ``:=`` requires at least one new variable to be defined. Each
``for`` has its own scope, new variables are not visible outside of this scope.

``for-in`` allows to specify two variables, in this case the first one would
contain a key or an index, and the second will be an item itself. 
``stream-for`` supports only one.

.. container:: explain-table
   :class: examples-table

  .. list-table::
     :widths: 40 60
     
     * - for each item in ``$list``, assign it to ``$item`` and run body
       - .. code::

            for $item in $list {
                print "Got an $item"
            }

     * - stream dictionary values (keys are ignored)
       - .. code::

            for $value in $map {
                put $value
            }

     * - stream dictionary keys (values are ignored)
       - .. code::

            for $key, _ in $map {
                put $value
            }

     * - make first 10 powers of 2
       - .. code::

            for $i in (range 10) {
                put (2 ** $i)
            }

     * - print file sizes in the current directory
       - .. code::

            ls | for $file {
                $stat := os stat $file
                print "$file size is {$stat.size} bytes"
            }

     * - consume function's input stream using :sym:`>>`, threat it like
         filenames and create a map with ``stat`` information for each file
       - .. code::

            fn file-stats {
                $stats := {}
                >> for $file {
                    $stats[$file] = os stat $file
                }
                put $stats
            }
            ls | file-stats

Filtering
---------

It's possible to iterate only on items that match a predicate using ``if``
syntax. Items, that don't match the predicate, are discarded. It's possible
to specify ``if`` multiple times. There's no ``else`` part.


.. container:: explain-table
   :class: examples-table

  .. list-table::
     :widths: 40 60
     
     * - print a first few even numbers
       - .. code::

            for $i in (range 10) if $i%2 == 0 {
                print "$i is even"
            }

     * - output files, whose file name is longer 20 symbols
       - .. code::

            ls | for $file if (len $file) > 20 {
                cat $file
            }

Pass Through
------------

Instead of using ``{ put $item }`` as a body, it's possible to use ``pass`` or
to to not provide body at all.

.. container:: explain-table
   :class: examples-table

  .. list-table::
     :widths: 40 60
     
     * - output a first few even numbers
       - ``for $i in (range 10) if $i%2 == 0``

     * - output file names, that are longer than 20 symbols
       - ``ls | for $f if (len $f) > 20``

     * - save file names, that are longer than 20 symbols, in a file
       - .. code::

            ls
              | for $f
                if (len $f) > 20
                pass > long-files.txt

Pattern Matching
----------------

String and list :topic:`pattern matching` can be used inside ``for``'s
declarations.


.. container:: explain-table
   :class: examples-table

  .. list-table::
     :widths: 40 60

     * - convert all jpg files to png
       - .. code::

           find . -name *.jpg
              | for "$f.jpg" {
                  convert "$f.jpg" "$f.png"
              }

     * - apply ``:colons`` formatter before assigning to a variable
       - .. code::


           cat /etc/passwd | for (colons)$user {
               print "{$user[0]}'s homedir is {$user[5]}"
           }

Direct Commands
---------------

A single command can be written without using ``{ }``. This should feel similar
to ``xargs -l1``, but with variables specified explicitly.

.. container:: explain-table
   :class: examples-table

  .. list-table::
     :widths: 40 60
     
     * - run ``uptime`` on all hosts via ssh
       - ``cat hosts.txt | for $h ssh $h uptime``

     * - convert all jpg files to png
       - .. code::

           find . -name *.jpg |
               for "{$f}.jpg" convert "$f.jpg" "$f.png"

..

    Discussion: this is, perhaps, too dense. Even if it's okay syntactically,
    it is maybe worth to put an arrow before command::

        cat hosts.txt | for $h -> ssh $h uptime


See Also
--------

* :word:`if`
* :topic:`pattern matching`
* :topic:`commands`
