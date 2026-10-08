python
import os
sys.path.append(os.getcwd())
import sygdb
sygdb.register_printers(gdb.current_objfile())
end
