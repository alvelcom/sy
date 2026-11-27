/* type_dir.c:43:NF */ extern Str VDirRef (Value v);
/* type_dir.c:49:NF */ extern Value MkCWD (Zone *z);
/* type_dir.c:75:NF */ extern Value VChangeDir (Zone *z, Value cwd, Str path);
/* type_dir.c:102:NF */ extern Tuple_int_Error OpenAt (Value cwd, Value name, int flags, mode_t mode);
/* type_dir.c:245:NF */ extern Error VDirGlob (Value cwd, Value pattern, bool (*found) (void *, ZStr), void *selfArg);
