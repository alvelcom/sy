/* type_fd.c:33:NF */ extern Value MkVFD (Zone *z, int fd, bool isWriter);
/* type_fd.c:59:NF */ extern Error vFDFormat (Value in, struct Format f, Writer w);
/* type_fd.c:64:NF */ extern Error vFDPretty (Value in, RichBlock b);
/* type_fd.c:69:NF */ extern u128 vFDHash (Value in, u128 chain);
/* type_fd.c:75:NF */ extern i8 vFDCompare (Value a, Value b);
/* type_fd.c:84:NF */ extern Error vFDClose (Value in);
/* type_fd.c:98:NF */ extern void sFDFree (void *self);
/* type_fd.c:114:NF */ extern Tuple_SinkImp_ARCPtr_Error vFDAsSink (Value in);
/* type_fd.c:132:NF */ extern Tuple_SrcImp_ARCPtr_Error vFDAsSource (Value in);
