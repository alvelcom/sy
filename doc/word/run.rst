:title: run
:word: run

.. role:: topic

.. role:: word

.. role:: sym

run
===

execute a command immediately

.. code::

    <run> = run <command>

``run`` is mostly used for situation when a command is stored in a variable or
when a command name needs to be escaped. ``run`` always evaluates its arguments
from left to right.


.. container:: explain-table
   :class: examples-table

  .. list-table::
     :widths: 40 60

     * - a command name can't start with a digit, hence name should be quoted
       - ``run "7z" e examples.7z``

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

     * - execute a function from a variable. :word:`wrap` remembers a command
         and its arguments and creates a 'wrap', which can be called later
       - .. code::

            $func := wrap print "Crash!"
            run $func "Boom!"

See Also
--------

* :topic:`commands`
* :word:`wrap`
