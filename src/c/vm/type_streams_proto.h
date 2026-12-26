/* type_streams.c:26:NF */ extern Value WrapSource (Zone *z, SrcImp imp, ARC *arc, Job closer);
/* type_streams.c:39:NF */ extern Value WrapSink (Zone *z, SinkImp imp, ARC *arc, Job closer);
/* type_streams.c:54:NF */ extern Error vStreamFormat (Value in, struct Format f, Writer w);
/* type_streams.c:59:NF */ extern Error vStreamPretty (Value in, RichBlock b);
/* type_streams.c:64:NF */ extern Error vStreamClose (Value in);
/* type_streams.c:94:NF */ extern Tuple_SrcImp_ARCPtr_Error vSourceAsSource (Value in);
/* type_streams.c:104:NF */ extern Tuple_SinkImp_ARCPtr_Error vSinkAsSink (Value in);
