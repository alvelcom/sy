:title: in
:word: in

.. role:: word

.. role:: sym

in
==

1. in :word:`for`, iterate over a specified list, map or another container::

        for $host in [1, 2, 3] {
            print ($number ** 2)
        }

2. a binary operator that checks an element (left argument) exists in a
   container (right argument).

   It has the same priority as comparison operations like :sym:`<=` or :sym:`>`
   and higher priority than logical operations :word:`and` or :word:`or`. All
   other operations are higher priority.

   .. container:: explain-table
      :class: examples-table
   
      .. list-table::
         :widths: 40 60

         * - check that item exists in a list
           - .. code::
    
               $list := [1, 2, [4], 6]

               put (1   in $list) # true
               put ([4] in $list) # true
               put (4   in $list) # false

         * - check key exists in a dictionary
           - .. code::
    
               $languages := {
                   python: null,
                   rust:   null,
                   go:     null,
               }
               $hasC  := "c"  in $map # false
               $hasGo := "go" in $map # true
         
         * - check if ``$age`` is a teenage-range of 13..18 inclusive.
           - .. code::
    
               if $age in (range 13 19) {
                   print "$age yo is a teenager"
               }

