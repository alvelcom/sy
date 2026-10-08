:title: null
:word: null

.. role:: topic

.. role:: word

.. role:: sym

null
====

is a constant representing absence of a value. ``null`` is a default value for
unset variables.

Even though ``null`` looks like a :topic:`bareword`, it is not, because it's
one of the exceptional words along with :word:`true` and :word:`false`. 

.. container:: explain-table
   :class: examples-table

  .. list-table::
     :widths: 40 60

     * - ``null`` is serialized as ``null``
       - .. code::

            /bin/echo null # => null

     * - ``null`` is a default value for unset options
       - .. code::

            fn opt-test --opt $opt {
                put $opt       
            }

            opt-test            # => null
            opt-test --opt 1    # => 1
            opt-test --opt null # => null

     * - ``null == null`` is ``true``
       - .. code::

            fn arg-test $arg? {
                if $arg == null {
                    print "Not set"
                } else {
                    print $arg
                }
            }

            arg-test       # => Not set
            arg-test null  # => Not set
            arg-test abc   # => abc

     * - :sym:`??` is useful to replace ``null`` with a predefined value
       - .. code::


            fn arg-test $arg? {
                print ($arg ?? "Not set")
            }

            arg-test       # => Not set
            arg-test null  # => Not set
            arg-test abc   # => abc

     * - ``null`` can't start bareword, use quotes
       - .. code::

            print  null/x  # syntax error
            print "null/x" # OK

See Also
--------

* :word:`and`
* :word:`or`
