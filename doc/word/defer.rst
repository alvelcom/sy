:title: defer
:word: defer

.. role:: topic

.. role:: word

.. role:: sym

defer
=====

delays execution until function return

.. code:: grammar

    <defer> = defer <command>

``defer``'s arguments are evaluated immediately, but the function call is
not executed until the surrounding function returns.

.. container:: explain-table
   :class: examples-table

  .. list-table::
     :widths: 40 60

     * - cleanup after processing is done
       - .. code::

            fn main {
                # create a temp file
                $tmp := mktemp
                defer rm -f $tmp

                # do processing
            }

     * - deferred functions calls are executed in last-in-first-out order
       - .. code::

            fn main {
                for $i in (range 10) {
                    defer print ($i ** 2)
                }
            }

See Also
--------

* :topic:`commands`
* :word:`wrap`
