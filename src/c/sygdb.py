import gdb
import gdb.printing

import traceback
import json

class StrPrinter:
    def __init__(self, val):
        self.val = val

    def to_string(self):
        len = int(self.val['len'])
        return 'S(%s)' % json.dumps(self.val['a'].string(length=len))

class StrBufPrinter:
    def __init__(self, val):
        self.val = val

    def children(self):
        len = int(self.val['len'])
        return [
            ('cap', str(self.val['cap'])),
            ('len', str(len)),
            ('a', json.dumps(self.val['a'].string(length=len))),
        ]

class SlicePrinter:
    def __init__(self, val):
        self.val = val

    def display_hint(self):
        return 'array'

    def children(self):
        len = int(self.val['len'])
        out = [
            ('cap', str(self.val['cap'])),
            ('len', str(len)),
        ]

        if len > 0:
            arrType = self.val['a'].type.target().array(len - 1).pointer()
            out += [('a', self.val['a'].cast(arrType).dereference())]
        else:
            out += [('a', self.val['a'])]
        return out

VTPlain = gdb.parse_and_eval("VTPlain")
VTIStr  = gdb.parse_and_eval("VTIStr")
VTStr   = gdb.parse_and_eval("VTStr")
VTList  = gdb.parse_and_eval("VTList")
VTRef   = gdb.parse_and_eval("VTRef")

StoredType = gdb.lookup_type("Stored")
charType = gdb.lookup_type("char")

ValueTypes = {int(kv[1].enumval): kv[0] for kv in gdb.lookup_type("ValueType").strip_typedefs().items()}

def getTightPtr(v):
    ptr = v['tightPtr']['ptr'] << 4
    return ptr.cast(StoredType.pointer())

def vType(v):
    num = int(v['type'] & ~0b1000)
    if num in ValueTypes:
        return ValueTypes[num]
    return num

class ValuePrinter:
    def __init__(self, val):
        self.val = val

    def children(self):
        tag = self.val['tag']
        if tag == VTPlain:
            type = vType(self.val)
            if type == "VInt":
                return [('int', self.val['_int']['i'])]
            if type == "VFloat":
                return [('float', self.val['_float']['f'])]
            if type == "VBool":
                return [('bool', self.val['_bool']['b'])]
            if type == "VNull":
                return [('null', 'null')]
            return [('type', type), ('data', self.val['data32'])]

        if tag == VTIStr:
            s = self.val['istr']['s'].bytes[1:].rstrip(b'\0')
            return [('istr', json.dumps(s.decode()))]

        if tag == VTStr:
            begin, end = self.val['str']['begin'], self.val['str']['end']
            stored = getTightPtr(self.val)
            s = stored['a'].cast(charType.pointer()).string(length=end)[begin:end]
            return [('str', json.dumps(s))]

        if tag == VTList:
            return [
                ('list', getTightPtr(self.val)),
                ('begin',self.val['str']['begin']),
                ('end',self.val['str']['end'])
            ]

        if tag == VTRef:
            return [
                ('ref', self.val['ref']['ptr']),
                ('data',self.val['ref']['data']),
            ]

        return [('tag', tag), ('type', int(tag))]

class MemValuePrinter:
    def __init__(self, val):
        self.val = val

    def children(self):
        out = [('v', self.val['v'])]
        return out

    def display_hint(self):
        return "array"

def lookup_type(val):
    if str(val.type) == 'Str':
        return StrPrinter(val)

    if str(val.type) == 'StrBuf':
        return StrBufPrinter(val)

    if str(val.type) == 'MemValue':
        if val.type.strip_typedefs().code == gdb.TYPE_CODE_STRUCT:
            return MemValuePrinter(val)

    if str(val.type) == 'Value':
        if val.type.strip_typedefs().code == gdb.TYPE_CODE_UNION:
            return ValuePrinter(val)

    while True:
        if val.type.strip_typedefs().code != gdb.TYPE_CODE_STRUCT:
            break

        if not val.type.has_key('a') or not val.type.has_key('len') or not val.type.has_key('cap'):
            break
        return SlicePrinter(val)

    return None

def getStr(val):
    return val['a'].string(length=int(val['len']))

class SELF(gdb.Function):
    """unbox .self of an interface type"""

    def __init__(self):
        super().__init__("SELF")

    def invoke(self, val):
        if val.type.strip_typedefs().code != gdb.TYPE_CODE_STRUCT:
            return None
        if not val.type.has_key('tab'):
            return None
        if not val['tab']:
            return None
        tab = val['tab'].dereference()
        if not tab.type.has_key('ifaceTI'):
            return None
        if not tab.type.has_key('selfTI'):
            return None

        if not tab['selfTI']:
            return None
        selfTI  = tab['selfTI'].dereference()

        type = gdb.lookup_type(getStr(selfTI['name'])).pointer()
        return val['self'].cast(type).dereference()

SELF()

def register_printers(objfile):
    gdb.printing.register_pretty_printer(objfile, lookup_type)
