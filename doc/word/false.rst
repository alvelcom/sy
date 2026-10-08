:title: false
:word: false

.. role:: topic

.. role:: word

.. role:: sym

false
=====

is a boolean constant representing the logical state of falsehood, the opposite
of :word:`true`.

Even though ``false`` looks like a :topic:`bareword`, it is not, because it's
one of the exceptional words along with :word:`null`. It's possible to start an
expression with ``false``.

.. container:: explain-table
   :class: examples-table

  .. list-table::
     :widths: 40 60
     
     * - see if ``check-item`` returns false any of ``$list`` elements
       - .. code::

            $seen := false
            for $item in $list {
                if (check-item $item) {
                    $seen = true
                    break
                }
            }

     * - ``false`` is not a bareword; when passed as a parameter, its type is
         boolean, not string
       - .. code::
            
            put false

     * - binary expression, ``$result`` will be ``false``
       - ``$result := true and false``

     * - can't start bareword with word false, use quotes
       - .. code::

            print  false/x  # syntax error
            print "false/x" # OK

See Also
--------

* :word:`and`
* :word:`or`
