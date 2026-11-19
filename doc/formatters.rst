:title: Formatters
:index: formatters
:prev: topic/pattern-matching.rst

.. role:: topic

.. role:: word

.. role:: sym

.. role:: colon

.. role:: at

.. role:: type

Formatters
==========

Basic Types
-----------

.. container:: full-width-table

   .. list-table::
     :widths: 20 80

     * - :colon:`bool`
       - convert to :type:`bool`

     * - :at:`bool`
       - convert :type:`bool` to :type:`string`

     * - :colon:`int`
       - convert to :type:`int`

     * - :at:`int`
       - convert :type:`int` to :type:`string`

     * - :colon:`float`
       - convert to :type:`float`

     * - :at:`float`
       - convert :type:`float` to :type:`string`

     * - :colon:`runes`
       - split :type:`string` into UTF-8 runes, return as list of :type:`string`

     * - :at:`runes`
       - concat list of :type:`string`

     * - :colon:`str`
       - must be a :type:`string`

     * - :at:`str`
       - must be a :type:`string`

Micro Formats
-------------

.. container:: full-width-table

   .. list-table::
     :widths: 20 80

     * - :colon:`ip`
       - parse string as IP address
     * - :at:`ip`
       - convert IP address to a string

     * - :colon:`ipnet`
       - parse string as IP network (IP/netsize)
     * - :at:`ipnet`
       - convert IP network to a string

     * - :colon:`semver`
       - parse string as a semantic version
     * - :at:`semver`
       - convert semantic version type to a string

     * - :colon:`shlex`
       - convert a POSIX shell command :type:`string` to a list of :type:`string`
     * - :at:`shlex`
       - convert a list of :type:`string` to a POSIX shell command

Formats
-------

.. container:: full-width-table

   .. list-table::
     :widths: 20 80

     * - :colon:`json`
       - parse string as JSON
     * - :at:`json`
       - convert a value to a JSON :type:`string`

     * - :colon:`csv`
       - parse a CSV line, result is a :type:`list`
     * - :at:`csv`
       - convert a list to a CSV line, result is a :type:`string`

     * - :colon:`columns`
       - split a line by spaces AWK-style, result is a :type:`list`
     * - :at:`columns`
       - join a :type:`list` with a single space, result is :type:`string`

     * - :colon:`yaml`
       - TBD
     * - :at:`yaml`
       - TBD

     * - :colon:`toml`
       - TBD
     * - :at:`toml`
       - TBD

Delimited Strings
-----------------

.. container:: full-width-table

   .. list-table::
     :widths: 20 80

     * - | :colon:`colons`
         | :colon:`commas`
         | :colon:`dashes`
         | :colon:`dots`
         | :colon:`lines`
         | :colon:`semicolons`
         | :colon:`slashes`
         | :colon:`spaces`
         | :colon:`tabs`
       - split string by "``:``" (colon), "``,``" (comma), and so on.
         Result is a :type:`list` of :type:`string`

     * - | :at:`colons`
         | :at:`commas`
         | :at:`dashes`
         | :at:`dots`
         | :at:`lines`
         | :at:`semicolons`
         | :at:`slashes`
         | :at:`spaces`
         | :at:`tabs`
       - join list of string by "``:``" (colon), "``,``" (comma), and so on.
         Result is :type:`string`


Durations
---------

.. container:: full-width-table

   .. list-table::
     :widths: 20 80

     * - :colon:`duration`
       - parse `go-style duration <https://pkg.go.dev/time#ParseDuration>`_
     * - :at:`duration`
       - format :type:`duration` as :type:`string`

     * - | :colon:`days`
         | :colon:`hours`
         | :colon:`minutes`
         | :colon:`seconds`
         | :colon:`milliseconds`
         | :colon:`microseconds`
         | :colon:`nanoseconds`
       - convert a number to :type:`duration` of corresponding units

     * - | :at:`days`
         | :at:`hours`
         | :at:`minutes`
         | :at:`seconds`
         | :at:`milliseconds`
         | :at:`microseconds`
         | :at:`nanoseconds`
       - convert :type:`duration` to :type:`float` or :type:`int` of
         correspondnig units


     * - :colon:`s` :colon:`ms` :colon:`µs` :colon:`ns`
       - aliases for :colon:`seconds`, :colon:`milliseconds`,
         :colon:`microseconds`, :colon:`nanoseconds`

     * - :at:`s` :at:`ms` :at:`µs` :at:`ns`
       - aliases for :at:`seconds`, :at:`milliseconds`,
         :at:`microseconds`, :at:`nanoseconds`

Datetime
--------

.. container:: full-width-table

    .. list-table::
      :widths: 20 80


      * - | :colon:`utc`
          | :colon:`local`
        - parse "YYYY-MM-DD hh:mm:ss.nnnnnnnnn" format date as UTC or local date
          correspondingly. Time and nanoseconds are optional.

      * - | :at:`utc`
          | :at:`local`
        - represent :type:`date` as a string

