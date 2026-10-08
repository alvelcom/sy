:title: continue
:word: continue

.. role:: word

.. role:: sym

continue
========

inside :word:`for` loop body, stop the current iteration of loop and continue
to the next one.

.. container:: explain-table
   :class: examples-table

  .. list-table::
     :widths: 40 60
     
     * - process all non empty lines
       - .. code::

            cat file.txt | for $line {
                if $line == "" {
                    continue
                }
                print $line
                # process line here
            }


See Also
--------

* :word:`for`
* :word:`break`
