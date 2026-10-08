:title: true
:word: true

.. role:: topic

.. role:: word

.. role:: sym

true
====

is a boolean constant representing the logical state of thuth, the opposite of
:word:`false`.

Even though ``true`` looks like a :topic:`bareword`, it is not, because it's
one of the exceptional words along with :word:`null`. It's possible to start an
expression with ``true``.

.. container:: explain-table
   :class: examples-table

  .. list-table::
     :widths: 40 60
     
     * - see if ``check-item`` returns true any of ``$list`` elements
       - .. code::

            $seen := false
            for $item in $list {
                if (check-item $item) {
                    $seen = true
                    break
                }
            }

     * - ``true`` is not a bareword; when passed as a parameter, its type is
         boolean, not string
       - .. code::
            
            put true

     * - binary expression, ``$result`` will be ``true``
       - ``$result := true or false``

     * - can't start bareword with word true, use quotes
       - .. code::

            print  true/x  # syntax error
            print "true/x" # OK

See Also
--------

* :word:`and`
* :word:`or`
