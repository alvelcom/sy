/* type_pipe.c:18:NF */ extern Value MkPipe (Zone *z, Value reader, Value writer);
/* type_pipe.c:46:NF */ extern Error vPipeFormat (Value in, struct Format f, Writer w);
/* type_pipe.c:57:NF */ extern Error vPipePretty (Value in, RichBlock b);
/* type_pipe.c:68:NF */ extern u128 vPipeHash (Value in, u128 chain);
/* type_pipe.c:73:NF */ extern i8 vPipeCompare (Value a, Value b);
/* type_pipe.c:86:NF */ extern Value vPipeIndex (Value in, Value field);
/* type_pipe.c:100:NF */ extern Error vPipeClose (Value in);
/* type_pipe.c:115:NF */ extern Tuple_SrcImp_ARCPtr_Error vPipeAsSource (Value pipe);
/* type_pipe.c:122:NF */ extern Tuple_SinkImp_ARCPtr_Error vPipeAsSink (Value pipe);
