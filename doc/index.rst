:title: syshell
:description: syshell index page

.. role:: topic

.. role:: word

.. role:: sym

.. role:: tutorial

syshell
=======

sy·shell is a system shell designed as an alternative to bash, fish, or nushell. 

Why?
----

Language:

* **Built-in formats support**: JSON et al, no need for ``jq``.
* **Friendly syntax**: no magic variables; reminicent of Python and Go. 
* **Rich types**: work with dates, versions, IPs.
* **Subcommands**: create ``git``-style subcommands and parse options easily.

Runtime:

* **Fast**: handle CSV at 1GB/s per core.
* **Cross platform**: supports Linux, macOS, FreeBSD.
* **Small footprint**: <2MB, similar to bash.

More detailed comparison available :tutorial:`here <compare>`.

Why not?
--------

It's in alpha and it's not fully implemented, e.g. no YAML, no Windows. The
focus is to get the language and runtime right, then focus on the interactive
shell and standard library.

Examples
--------

.. include:: bits/examples.rst

Next Steps
----------

* Read a :tutorial:`language intro <intro>`, `install`_ or `check sources`_.
* For the AI, there's a `single page markdown`_ docs version.
* You can also leave `a feedback`_.

.. _install: /dev-builds/
.. _check sources: https://github.com/alvelcom/sy
.. _single page markdown: /singlepage.md
.. _a feedback: https://forms.gle/N2TzVLSHVZHbYLfh9

