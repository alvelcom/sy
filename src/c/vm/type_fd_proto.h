/* type_fd.c:34:NF */ extern Value MkVFD (Zone *z, int fd, bool isWriter);
/* type_fd.c:56:NF */ extern Error vFDFormat (Value in, struct Format f, Writer w);
/* type_fd.c:61:NF */ extern Error vFDPretty (Value in, RichBlock b);
/* type_fd.c:66:NF */ extern u128 vFDHash (Value in, u128 chain);
/* type_fd.c:72:NF */ extern i8 vFDCompare (Value a, Value b);
/* type_fd.c:81:NF */ extern Error vFDClose (Value in);
/* type_fd.c:95:NF */ extern void sFDFree (void *self);
/* type_fd.c:111:NF */ extern Tuple_SinkImp_ARCPtr_Error vFDAsSink (Value in);
/* type_fd.c:129:NF */ extern Tuple_Source_ARCPtr_Error vFDAsSource (Value in);
