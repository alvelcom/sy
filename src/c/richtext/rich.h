// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#pragma once

#include "core/fmt.h"
#include "core/buffered_io.h"

typedef enum {
    NoColor = 0,
    RGBColor,

    BlackColor, 
	MaroonColor, 
	GreenColor, 
	OliveColor, 
	NavyColor, 
	PurpleColor, 
	TealColor, 
	SilverColor, 

	GreyColor, 
	RedColor, 
	LimeColor, 
	YellowColor, 
	BlueColor, 
	FuchsiaColor, 
	AquaColor,
	WhiteColor,
} ColorTag;

typedef struct {
    ColorTag tag;
    union {
        u32 rgba;
        struct { u8 r, g, b, a; };
    };
} Color;

#define BLACK ((Color){ BlackColor })
#define MAROON ((Color){ MaroonColor })
#define GREEN ((Color){ GreenColor })
#define OLIVE ((Color){ OliveColor })
#define NAVY ((Color){ NavyColor })
#define PURPLE ((Color){ PurpleColor })
#define TEAL ((Color){ TealColor })
#define SILVER ((Color){ SilverColor })
#define GREY ((Color){ GreyColor })
#define RED ((Color){ RedColor })
#define LIME ((Color){ LimeColor })
#define YELLOW ((Color){ YellowColor })
#define BLUE ((Color){ BlueColor })
#define FUCHSIA ((Color){ FuchsiaColor })
#define AQUA ((Color){ AquaColor })
#define WHITE ((Color){ WhiteColor })

static inline bool ColorEq(Color a, Color b) {
    return a.tag == b.tag && (a.tag != RGBColor || a.rgba == b.rgba);
}

INTERFACE(Style)
END_INTERFACE

typedef struct {
    Color color;

    Tri bold      : 2;
    Tri italic    : 2;
    Tri underline : 2;
    Tri monospace : 2;
    Tri wrap      : 2; // default is true
    Tri sticky    : 2;
    Tri breaks    : 2;
} TextStyle;
TYPE_INFO_PROTO(TextStyle);

static always_inline TextStyle TextStyleJoin(TextStyle a, TextStyle b) {
    return (TextStyle){
        .color     = b.color.tag ? b.color : a.color,
        .bold      = TriJoin(a.bold, b.bold),
        .italic    = TriJoin(a.italic, b.italic),
        .underline = TriJoin(a.underline, b.underline),
        .monospace = TriJoin(a.monospace, b.monospace),
        .wrap      = TriJoin(a.wrap, b.wrap),
        .sticky    = TriJoin(a.sticky, b.sticky),
        .breaks    = TriJoin(a.breaks, b.breaks),
    };
}

INTERFACE_PROTO(RichBlock);
INTERFACE_PROTO(RichText);
INTERFACE_PROTO(RichTable);
INTERFACE_PROTO(RichList);

INTERFACE_METHODS(RichText)
    const RichTextTab *RichText;

    Error (*Text)(void *self, TextStyle style, Str text);
    Error (*Link)(void *self, TextStyle style, Str url, Str text);
END_INTERFACE

INTERFACE_METHODS(RichBlock)
    const RichTextTab *RichText;

    RichTable (*Table)(void *self, const Style style, i32 columns);
    RichList  (*List)(void *self, const Style style);
    RichBlock (*Block)(void *self, const Style style);

    Error (*EndTable)(void *self, RichTable table);
    Error (*EndList)(void *self, RichList list);
    Error (*EndBlock)(void *self, RichBlock block);
END_INTERFACE

INTERFACE_METHODS(RichList)
    const RichTextTab *RichText;
    const RichBlockTab *RichBlock;

    Error (*Item)(void *self, const Style style); // call before each item
END_INTERFACE

INTERFACE_METHODS(RichTable)
    const RichTextTab *RichText;

    Error (*Row)(void *self, const Style style); // call before each row
    Error (*Cell)(void *self, const Style style, i32 span); // call before each cell
END_INTERFACE

#define NO_STYLE  ((TextStyle){})
#define BOLD      ((TextStyle){ .bold = True })
#define ITALIC    ((TextStyle){ .italic = True })
#define UNDERLINE ((TextStyle){ .underline = True })
#define STICKY    ((TextStyle){ .sticky = True })
#define NO_WRAP   ((TextStyle){ .wrap = False })
#define NO_BREAK  ((TextStyle){ .breaks = False })

#define BOOL_STYLE ((TextStyle){ .color = GREEN })
#define NUM_STYLE  ((TextStyle){ .color = GREEN, .wrap = False })
#define NULL_STYLE ((TextStyle){ .color = BLUE })
#define KEY_STYLE  ((TextStyle){ .color = OLIVE, })
#define STR_STYLE  ((TextStyle){ .color = BLUE, .wrap = False })
#define FMT_STYLE  ((TextStyle){ .sticky = True })
#define INTERNAL_STYLE ((TextStyle){ .color = RED, .wrap = False })

IMPLEMENT_PROTO(Style, IndentStyle, i32);

typedef struct {
    struct {
        Str open, close, sep;
    } one, multi;
    Str empty;
} Collapsable;
TYPE_INFO_PROTO(Collapsable);
IMPLEMENT_PROTO(Style, CollapsableStyle, Collapsable);

extern const Collapsable MapCollapsable, ListCollapsable, CallCollapsable;
#define MAP_STYLE  MkIfaceUnqual(CollapsableStyle, &MapCollapsable)
#define LIST_STYLE MkIfaceUnqual(CollapsableStyle, &ListCollapsable)
#define CALL_STYLE MkIfaceUnqual(CollapsableStyle, &CallCollapsable)

bool      RichBlockSupports(Writer w);
RichBlock NewRichBlock(Writer w);
Error     EndRichBlock(Writer w, RichBlock block);

/*
 * RichPrint machinery
 */
typedef struct {
    RichText rich;
    struct Format fmt;
    TextStyle style;
    Bytes tmp;
} RichPrintState;

#define RichPrint(rt, ...) ({                                   \
    RichPrintState RichPrint_state = {                          \
        .rich = (RichText){ (rt).tab->RichText, (rt).self },    \
        .fmt = F(),                                   \
    };                                                          \
    defer { free(RichPrint_state.tmp.a); }                      \
    REDUCE(_RICH_TEXT_SINGLE, &RichPrint_state, NoError, ERR_SEQ, __VA_ARGS__, S(""));  \
})

#define RichPrintln(rt, ...) RichPrint(rt, __VA_ARGS__, "\n")

#define _RICH_TEXT_SINGLE(state, in)            \
    _Generic(in,                                \
        i64 :          richPrintI64,            \
        i32 :          richPrintI64,            \
        f64 :          richPrintF64,            \
        Str :          richPrintStr,            \
        bool:          richPrintBool,           \
        Error:         richPrintError,          \
        char *:        richPrintCStr,           \
        const char *:  richPrintCStr,           \
        Interface:     richPrintIface,          \
        Color:         richPrintSetColor,       \
        TextStyle:     richPrintSetTextStyle,   \
        struct Format: richPrintApplyFmt        \
    )(state, in)

#define _RICH_PRINT_TYPE_DECLARE(name, type)                            \
    static always_inline Error                                          \
    richPrint##name(RichPrintState *state, type x) {                    \
        state->tmp.len = 0;                                             \
        Writer w = MkIface(BytesWriter, &state->tmp);                   \
        TRY(Format##name(w, state->fmt, x));                            \
        state->fmt = F();                                     \
        TRY(ICALL(                                                      \
            state->rich, Text, state->style, BytesToStr(state->tmp)     \
        ));                                                             \
        state->style = (TextStyle){};                                   \
        return NoError;                                                 \
    }

_RICH_PRINT_TYPE_DECLARE(I64, i64);
_RICH_PRINT_TYPE_DECLARE(U64, u64);
_RICH_PRINT_TYPE_DECLARE(F64, f64);
_RICH_PRINT_TYPE_DECLARE(Str, Str);
_RICH_PRINT_TYPE_DECLARE(CStr, const char *);
_RICH_PRINT_TYPE_DECLARE(Bool, bool);
_RICH_PRINT_TYPE_DECLARE(Iface, Interface);

static always_inline Error richPrintError(RichPrintState *state, Error err) {
    state->tmp.len = 0;                                             
    Writer w = MkIface(BytesWriter, &state->tmp);                   
    ICALL(err, Error, w);
    state->fmt = F();                                     
    TRY(ICALL(                                                      
        state->rich, Text, state->style, BytesToStr(state->tmp)     
    ));                                                             
    state->style = (TextStyle){};                                   
    return NoError;
}

static always_inline Error richPrintSetTextStyle(RichPrintState *state, TextStyle style) {
    state->style = TextStyleJoin(state->style, style);
    return NoError;
}

static always_inline Error richPrintSetColor(RichPrintState *state, Color color) {
    state->style.color = color;
    return NoError;
}

static always_inline Error richPrintApplyFmt(RichPrintState *state, struct Format fmt) {
    state->fmt = fmt;
    return NoError;
}
