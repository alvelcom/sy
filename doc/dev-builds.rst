:title: Dev Builds

.. role:: tutorial

Dev Builds
**********

.. raw:: html
    :file: dev-builds-list.html

Linux binaries should work on any modern distribution. Each archive contains
several builds and a few extra files:

.. code::
   :class: ascii-art

    sy
    ├── sy        # release build
    ├── sy.debug  # -O0, sometimes with address sanitizer, >4x slower
    ├── sy.small  # -Os
    ├── LICENSE
    └── carapace  # univeral completion binary

To install, unpack and put binaries somewhere in the ``PATH``. For pre-releases
it's recommended to not install them system wide, instead it's better to
install them in the user's home::

    tar -xaf <archive-name>
    mkdir -p ~/bin
    export PATH="$PATH":~/bin
    cp sy/sy* sy/carapace ~/bin

Now you can run ``sy help`` or just ``sy`` to start the interactive shell. If
you encounter any bug, please try to reproduce it with ``sy.debug`` first
before reporting it. 

Here is a hello world script::

    #!/usr/bin/env sy

    $welcome := {
        en: "Hello, World!",
        es: "¡Hola, mundo!",
        fr: "Bonjour, le monde!",
        de: "Hallo, Welt!",
        zh: "你好，世界！",
    }

    print $welcome.en # => Hello, World!

syshell is not a POSIX shell, please check :tutorial:`language tutorial <intro>`
to get started.
