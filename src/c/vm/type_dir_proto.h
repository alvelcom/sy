/* type_dir.c:44:NF */ extern Str VDirRef (Value v);
/* type_dir.c:50:NF */ extern Value MkCWD (Zone *z);
/* type_dir.c:76:NF */ extern Value MkRootDir (Zone *z);
/* type_dir.c:80:NF */ extern Value VChangeDir (Zone *z, Value cwd, Str path);
/* type_dir.c:107:NF */ extern Tuple_int_Error OpenAt (Value cwd, Value name, int flags, mode_t mode);
/* type_dir.c:380:NF */ extern Error VDirGlobEx (Value cwd, Value pattern, bool (*found) (void *, int, ZStr, ZStr), void *selfArg);
/* type_dir.c:455:NF */ extern Error VDirGlob (Value cwd, Value pattern, bool (*found) (void *, ZStr), void *selfArg);
/* type_dir.c:479:NF */ extern Value VDirGlobSingle (Value cwd, Value pattern);
