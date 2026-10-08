:title: break
:word: break

.. role:: word

.. role:: sym

break
=====

inside :word:`for` loop body, break out of the inner-most loop.

.. container:: explain-table
   :class: examples-table

  .. list-table::
     :widths: 40 60
     
     * - print file lines until the first empty one
       - .. code::

            cat file.txt | for $line {
                if $line == "" {
                    break
                }
                print $line
            }

See Also
--------

* :word:`continue`
