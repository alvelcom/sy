/* type_error.c:6:NF */ extern Error mkVMError (VM *vm, Bytes b, Error writeErr);
/* type_error.c:64:NF */ extern Error MkStackTrace (VM *vm, Error wrapped);
/* type_error.c:84:NF */ extern Error vErrorFormat (Value v, struct Format fmt, Writer w);
/* type_error.c:90:NF */ extern Error vErrorPretty (Value v, RichBlock b);
/* type_error.c:96:NF */ extern Error vStaticErrorFormat (Value v, struct Format fmt, Writer w);
/* type_error.c:102:NF */ extern Error vStaticErrorPretty (Value v, RichBlock b);
/* type_error.c:108:NF */ extern Value ErrorToValue (VM *vm, Error err);
