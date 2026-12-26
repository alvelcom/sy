/* type_error.c:6:NF */ extern Error mkVMError (VM *vm, Bytes b, Error writeErr);
/* type_error.c:63:NF */ extern Error MkStackTrace (VM *vm, Error wrapped);
/* type_error.c:83:NF */ extern Error vErrorFormat (Value v, struct Format fmt, Writer w);
/* type_error.c:89:NF */ extern Error vErrorPretty (Value v, RichBlock b);
/* type_error.c:95:NF */ extern Error vStaticErrorFormat (Value v, struct Format fmt, Writer w);
/* type_error.c:101:NF */ extern Error vStaticErrorPretty (Value v, RichBlock b);
/* type_error.c:107:NF */ extern Value ErrorToValue (VM *vm, Error err);
