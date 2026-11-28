/* type_dir.c:44:NF */ extern Str VDirRef (Value v);
/* type_dir.c:50:NF */ extern Value MkCWD (Zone *z);
/* type_dir.c:76:NF */ extern Value VChangeDir (Zone *z, Value cwd, Str path);
/* type_dir.c:103:NF */ extern Tuple_int_Error OpenAt (Value cwd, Value name, int flags, mode_t mode);
/* type_dir.c:376:NF */ extern Error VDirGlobEx (Value cwd, Value pattern, bool (*found) (void *, int, ZStr, ZStr), void *selfArg);
/* type_dir.c:451:NF */ extern Error VDirGlob (Value cwd, Value pattern, bool (*found) (void *, ZStr), void *selfArg);
/* type_dir.c:475:NF */ extern Value VDirGlobSingle (Value cwd, Value pattern);
