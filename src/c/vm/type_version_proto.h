/* type_version.c:24:NF */ extern Value MkSemVer (Zone *z, i32 major, i32 minor, i32 patch, Str preRelease, Str build);
/* type_version.c:57:NF */ extern Error vVersionInnerFormat (Value in, Writer w);
/* type_version.c:67:NF */ extern u128 vVersionHash (Value in, u128 chain);
/* type_version.c:73:NF */ extern Error vVersionFormat (Value in, struct Format fmt, Writer w);
/* type_version.c:79:NF */ extern Error vVersionToJSON (Value in, Writer w);
/* type_version.c:85:NF */ extern Error vVersionPretty (Value in, RichBlock b);
/* type_version.c:145:NF */ extern i8 vVersionCompare (Value a, Value b);
/* type_version.c:170:NF */ extern Value vVersionIndex (Value in, Value key);
/* type_version.c:196:NF */ extern Value vVersionIndexSet (Zone *z, Value ver, Value key, Value value);
