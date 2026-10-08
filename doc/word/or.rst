:title: or
:word: or

.. role:: topic

.. role:: word

.. role:: sym

or
==

is a logical binary operation. It has the lowest priority across all binary
operations.

``or`` works on booleans and null with the following rules:

.. container:: small-table centered-td

  .. list-table::
     :header-rows: 1

     * - boolean logic
       - tri-state logic

     * - .. list-table::
            :header-rows: 1
       
            * - ``a``
              - ``b``
              - ``a or b``
       
            * - false
              - false
              - false
            * - false
              - true
              - true
            * - true
              - false
              - true
            * - true
              - true
              - true
   
       - .. list-table::
            :header-rows: 1
       
            * - ``a``
              - ``b``
              - ``a or b``
       
            * - null
              - false
              - null
            * - false
              - null
              - null
            * - null
              - true
              - true
            * - true
              - null
              - true

``or`` has short-circuiting: if the first argument is true, then the second
argument is not evaluated, true is returned straight away.

.. container:: explain-table
   :class: examples-table

  .. list-table::
     :widths: 40 60
     
     * - binary expression, ``$result`` will be ``true``
       - ``$result := true or false``

     * - binary expression, ``$result`` will be ``null``
       - ``$result := null or null``

     * - short-circuiting, the ``expensive call`` is never called, ``$result``
         will be ``true``
       - ``$result := true or (expensive call)``

     * - ``or`` is not a keyword
       - .. code::

            print  or/x  # OK
            print "or/x" # same as previous

See Also
--------

* :word:`and`
* :word:`true` and :word:`false`
* :word:`null`
