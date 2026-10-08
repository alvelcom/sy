// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include "core/unicode.h"
#include "testing/testing.h"

static struct {
    rune r;
    UnicodeCategory cat;
    rune upper;
    rune lower;
    bool wide;
} categoryTC[] = {
    { U'A', UnicodeLu, U'A', U'a' },
    { U'V', UnicodeLu, U'V', U'v' },
    { U'Z', UnicodeLu, U'Z', U'z' },
    { U'Ä', UnicodeLu, U'Ä', U'ä' },
    { U'Ü', UnicodeLu, U'Ü', U'ü' },
    { U'a', UnicodeLl, U'A', U'a' },
    { U'v', UnicodeLl, U'V', U'v' },
    { U'z', UnicodeLl, U'Z', U'z' },
    { U'ä', UnicodeLl, U'Ä', U'ä' },
    { U'ü', UnicodeLl, U'Ü', U'ü' },

    { U'Á', UnicodeLu, U'Á', U'á' },
    { U'Ç', UnicodeLu, U'Ç', U'ç' },
    { U'É', UnicodeLu, U'É', U'é' },
    { U'Í', UnicodeLu, U'Í', U'í' },
    { U'Ñ', UnicodeLu, U'Ñ', U'ñ' },
    { U'Ó', UnicodeLu, U'Ó', U'ó' },
    { U'Ú', UnicodeLu, U'Ú', U'ú' },
    { U'Ᾰ', UnicodeLu, U'Ᾰ', U'ᾰ' },
    { U'á', UnicodeLl, U'Á', U'á' },
    { U'ç', UnicodeLl, U'Ç', U'ç' },
    { U'é', UnicodeLl, U'É', U'é' },
    { U'í', UnicodeLl, U'Í', U'í' },
    { U'ñ', UnicodeLl, U'Ñ', U'ñ' },
    { U'ó', UnicodeLl, U'Ó', U'ó' },
    { U'ú', UnicodeLl, U'Ú', U'ú' },

    { U'Ǆ', UnicodeLu, U'Ǆ', U'ǆ' },
    { U'ǅ', UnicodeLt, U'Ǆ', U'ǆ' },
    { U'ǆ', UnicodeLl, U'Ǆ', U'ǆ' },

    { U'А', UnicodeLu, U'А', U'а' },
    { U'Ф', UnicodeLu, U'Ф', U'ф' },
    { U'Ы', UnicodeLu, U'Ы', U'ы' },
    { U'Я', UnicodeLu, U'Я', U'я' },
    { U'Й', UnicodeLu, U'Й', U'й' },
    { U'Ї', UnicodeLu, U'Ї', U'ї' },
    { U'Ё', UnicodeLu, U'Ё', U'ё' },
    { U'а', UnicodeLl, U'А', U'а' },
    { U'ф', UnicodeLl, U'Ф', U'ф' },
    { U'ы', UnicodeLl, U'Ы', U'ы' },
    { U'я', UnicodeLl, U'Я', U'я' },
    { U'й', UnicodeLl, U'Й', U'й' },
    { U'ї', UnicodeLl, U'Ї', U'ї' },
    { U'ё', UnicodeLl, U'Ё', U'ё' },

    { U'Α', UnicodeLu, U'Α', U'α' },
    { U'Δ', UnicodeLu, U'Δ', U'δ' },
    { U'Ω', UnicodeLu, U'Ω', U'ω' },
    { U'α', UnicodeLl, U'Α', U'α' },
    { U'δ', UnicodeLl, U'Δ', U'δ' },
    { U'ω', UnicodeLl, U'Ω', U'ω' },

    { U'木', UnicodeLo, .wide = true },
    { U'山', UnicodeLo, .wide = true },
    { U'明', UnicodeLo, .wide = true },
    { U'休', UnicodeLo, .wide = true },

    { U'조', UnicodeLo, .wide = true },
    { U'한', UnicodeLo, .wide = true },
    { U'글', UnicodeLo, .wide = true },

    { U'§', UnicodePo },
    { U'¶', UnicodePo },

    { U'±', UnicodeSm },
    { U'≠', UnicodeSm },
    { U'≤', UnicodeSm },
    { U'≥', UnicodeSm },

    { U'©', UnicodeSo },
    { U'®', UnicodeSo },
    { U'™', UnicodeSo },

    { U'🐚', UnicodeSo, .wide = true },
    { U'🏠', UnicodeSo, .wide = true },
    { U'😀', UnicodeSo, .wide = true },
    { U'🚀', UnicodeSo, .wide = true },
};

void TestUnicodeCategories() {
    for (i32 i = 0; i < ARRAY_LEN(categoryTC); i++) {
        auto tc = categoryTC[i];
        Printf("%d: %U '%c'\n", i, tc.r, tc.r, tc.r);
        ExpectISizeEqual(RuneGeneralCategory(tc.r), tc.cat & 0b111000);
        ExpectBoolEqual(RuneIsLetter(tc.r), (tc.cat & 0b111000) == UnicodeL);
        ExpectBoolEqual(RuneIsLower(tc.r), tc.cat == UnicodeLl);
        ExpectBoolEqual(RuneIsUpper(tc.r), tc.cat == UnicodeLu);
        if (tc.lower) {
            ExpectRuneEqual(RuneToLower(tc.r), tc.lower);
        } else {
            ExpectRuneEqual(RuneToLower(tc.r), tc.r);
        }
        if (tc.upper) {
            ExpectRuneEqual(RuneToUpper(tc.r), tc.upper);
        } else {
            ExpectRuneEqual(RuneToUpper(tc.r), tc.r);
        }
        
        if (tc.wide) {
            ExpectISizeEqual(RuneMonoWidth(tc.r), 2);
        } else {
            ExpectISizeEqual(RuneMonoWidth(tc.r), 1);
        }
    }
}


static struct {
    Str msg;
    i32 monoWidth;
} monoWidthTestCases[] = {
    { S("አህ፣ ሰላም! አንተን ማየት ጥሩ ነው፣ ሀፐ!"),           28 }, // amharic
    { S("أهلا! سعيد برؤيتك، ياء!"),                 23 }, // arabic
    { S("Ա՜, բարև։ Ուրախ եմ քեզ տեսնել, Ֆև։"),     34 }, // armenian
    { S("Ах, здравей! Радвам се да те видя, ья!"), 38 }, // bulgarian
    { S("啊，你好！很高兴见到你，做！"),           28 }, // chinese
    { S("Ah, ahoj! Rád tě vidím, zřůš!"),          29 }, // czech
    { S("Ah, hej! Godt at se dig, zæøå!"),         30 }, // danish
    { S("Ah, hallo! Leuk je te zien, zë!"),        31 }, // dutch
    { S("Ah, hello! Good to see you, z!"),         30 }, // english
    { S("Ah, saluton! Bela vidi vin, zĉŭ!"),       32 }, // esperanto
    { S("Ah, hei! Kiva nähdä sinua, zåö!"),        31 }, // finnish
    { S("Ah, salut! C'est beau de te voir, zœæç!"),39 }, // french
    { S("ა, გამარჯობა! მიხარია შენი ნახვა, ჰჭ!"),  37 }, // georgian
    { S("Ah, hallo! Schön dich zu sehen, zäß!"),   36 }, // german
    { S("Α, γεια! Χαίρομαι που σε βλέπω, Ωώ!"),    35 }, // greek
    { S("אח, שלום! טוב לראות אותך, תץ!"),          29 }, // hebrew
    { S("अ, नमस्ते! तुम्हें देखकर खुशी हुई, हज्ञ!"),         30 }, // hindi
    { S("Ah, szia! Jó téged látni, zőű!"),         30 }, // hungarian
    { S("Ah, hæ! Gaman að sjá þig, zö!"),          29 }, // icelandic
    { S("Ah, ciao! Bello vederti, zè!"),           28 }, // italian
    { S("あ、こんにちは！嬉しいです、ん。"),       32 }, // japanese
    { S("អា, សួស្តី! រីករាយដែលបានជួបអ្នក, កអ!"),         30 }, // khmer
    { S("아, 안녕! 반가워요, 힣!"),                23 }, // korean
    { S("Ah, sveiki! Prieks tevi redzēt, žāč!"),   36 }, // latvian
    { S("Ah, hei! Godt å se deg, zæøå!"),          29 }, // norwegian
    { S("Ah, cześć! Miło cię widzieć, złąż!"),     34 }, // polish
    { S("Ah, olá! Que bom te ver, zãçó!"),         30 }, // portuguese
    { S("Ah, salut! Mă bucur să te văd, zț!"),     34 }, // romanian
    { S("Ах, привет! Рад тебя видеть, ъёя!"),      33 }, // russian
    { S("Ах, здраво! Лепо је видети те, шђћ!"),    35 }, // serbian
    { S("¡Ah, hola! Qué gusto verte, zañú!"),      33 }, // spanish
    { S("Ah, hej! Kul att se dig, zåäö!"),         30 }, // swedish
    { S("அ, வணக்கம்! உன்னை காண்பதில் மகிழ்ச்சி, னழ!"),    35 }, // tamil
    { S("อ๊ะ สวัสดี! ดีใจที่ได้เจอคุณ, กฮ!"),              25 }, // thai
    { S("ཨཱ, བཀྲ་ཤིས་བདེ་ལེགས། མཇལ་ནས་དགའ་པོ་བྱུང་, ཀཨ!"), 38 }, // tibetan
    { S("Ah, merhaba! Seni görmek güzel, zğşı!"),  37 }, // turkish
    { S("Ах, привіт! Радий бачити, ґїя!"),         30 }, // ukrainian
    { S("آہ، سلام! دیکھ کر خوشی ہوئی، ےآ!"),        32 }, // urdu
    { S("A, chào! Rất vui được gặp bạn, yễ!"),     34 }, // vietnamese
};

void TestUnicodeMonoWidth() {
    for (i32 i = 0; i < ARRAY_LEN(monoWidthTestCases); i++) {
        auto tc = monoWidthTestCases[i];
        Printf("Message: %q\n", tc.msg);
        ExpectISizeEqual(StrMonoWidth(tc.msg), tc.monoWidth);
    }
}
