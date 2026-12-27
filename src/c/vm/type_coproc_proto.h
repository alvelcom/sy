/* type_coproc.c:16:NF */ extern Value MkCoProc (VM *vm, Value func, Value input, Value output);
/* type_coproc.c:47:NF */ extern Error vCoProcFormat (Value in, struct Format f, Writer w);
/* type_coproc.c:56:NF */ extern Error vCoProcPretty (Value in, RichBlock b);
/* type_coproc.c:65:NF */ extern Error vCoProcClose (Value in);
/* type_coproc.c:93:NF */ extern Value vCoProcIndex (Value in, Value field);
/* type_coproc.c:107:NF */ extern Tuple_SrcImp_ARCPtr_Error vCoProcAsSource (Value in);
/* type_coproc.c:119:NF */ extern Tuple_SinkImp_ARCPtr_Error vCoProcAsSink (Value in);
