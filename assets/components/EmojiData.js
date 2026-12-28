// Emoji shown by EmojiPanel. The picker draws Discord's own artwork (Twemoji, CC-BY 4.0, from the
// @discordapp/twemoji package) as PNGs in assets/images/emoji; the inserted text is plain Unicode. A code point
// added here needs its PNG there too.
//
//   bbm        the code points shown by default: the BBM emoticons (faces), then every hand gesture and the
//              heart (the one used in reactions). Grouped as on BBM's emoticon sheet.
//   categories the older Android 4.3 style list; with Settings > General > More Emoji it follows the BBM set,
//              minus anything BBM already has.
//
// To move an emoji between the two sets, add or remove its code point in bbm below.
// Single BMP symbols get U+FE0F so they render as emoji, not as text glyphs.

var bbm = [
    // Happy
    0x1F604, 0x1F603, 0x1F600, 0x1F60A, 0x1F601, 0x1F606, 0x1F605, 0x1F602, 0x1F609, 0x1F60B, 0x1F61C, 0x1F61D,
    0x1F61B, 0x1F60E, 0x1F607, 0x1F60F, 0x1F60C, 0x1F633,
    // Romance
    0x1F60D, 0x1F618, 0x1F617, 0x1F619, 0x1F61A,
    // Angry
    0x1F620, 0x1F621, 0x1F624, 0x1F608, 0x1F616, 0x1F623,
    // Sad
    0x1F61E, 0x1F614, 0x1F622, 0x1F62D, 0x1F625, 0x1F630, 0x1F613, 0x1F629, 0x1F62B, 0x1F628, 0x1F631, 0x1F612,
    0x1F615, 0x1F61F, 0x1F62C, 0x1F626, 0x1F627,
    // Tired
    0x1F62A, 0x1F634, 0x1F635, 0x1F610, 0x1F611, 0x1F636, 0x1F62E, 0x1F62F, 0x1F632,
    // Things you do
    0x1F64B, 0x1F64F,
    // Hand gestures
    0x1F44B, 0x1F450, 0x1F446, 0x1F447, 0x1F449, 0x1F448, 0x261D, 0x1F44F, 0x1F44D, 0x1F44E, 0x1F44C,
    0x1F44A, 0x270A, 0x270C, 0x270B,
    // Heart (reactions)
    0x2764
];

// Code points that were checked on a device and are drawn as Android 4.3 pictures (no BBM glyph over them).
// They only show with "More Emoji".
var demoted = [
    0x1F637, 0x1F47F, 0x2615, 0x1F375, 0x1F374, 0x1F355, 0x1F37A, 0x1F37B, 0x1F377, 0x1F378, 0x1F379, 0x1F382, 0x1F370,
    0x1F44B, 0x1F450, 0x1F446, 0x1F447, 0x1F449, 0x1F448, 0x261D, 0x1F44F, 0x1F44D, 0x1F44E, 0x1F44C,
    0x1F44A, 0x270A, 0x270C, 0x270B, 0x1F3A7, 0x2764, 0x1F494, 0x1F48B, 0x1F339, 0x1F48D, 0x1F490, 0x1F411,
    0x1F427, 0x1F437, 0x1F430, 0x1F420, 0x1F436, 0x1F431, 0x1F426, 0x1F41B, 0x1F435, 0x1F47D, 0x1F480, 0x1F47B,
    0x1F4A9, 0x1F385, 0x2708, 0x1F697, 0x1F699, 0x1F68C, 0x1F689, 0x2744, 0x2600, 0x2614, 0x26A1, 0x1F308,
    0x1F319, 0x2602, 0x1F525, 0x1F4F7, 0x1F3AC, 0x2709, 0x1F4A1, 0x1F3B5, 0x1F3B6, 0x2B50, 0x1F451, 0x1F4FB,
    0x1F381, 0x1F389, 0x2705, 0x274C, 0x2B55, 0x1F4AC, 0x1F550, 0x1F4B0, 0x1F4B5, 0x1F3C8, 0x26BD, 0x1F3C0,
    0x1F4DE, 0x1F4F1
];

var categories = [
    [ // people
        "\ud83d\ude04", "\ud83d\ude03", "\u263a\ufe0f", "\ud83d\ude09", "\ud83d\ude0d", "\ud83d\ude18", "\ud83d\ude1a", "\ud83d\ude1c",
        "\ud83d\ude1d", "\ud83d\ude33", "\ud83d\ude01", "\ud83d\ude14", "\ud83d\ude0c", "\ud83d\ude12", "\ud83d\ude1e", "\ud83d\ude23",
        "\ud83d\ude22", "\ud83d\ude02", "\ud83d\ude2d", "\ud83d\ude2a", "\ud83d\ude25", "\ud83d\ude30", "\ud83d\ude13", "\ud83d\ude29",
        "\ud83d\ude2b", "\ud83d\ude28", "\ud83d\ude31", "\ud83d\ude20", "\ud83d\ude21", "\ud83d\ude24", "\ud83d\ude16", "\ud83d\ude06",
        "\ud83d\ude0b", "\ud83d\ude37", "\ud83d\ude35", "\ud83d\ude32", "\ud83d\udc7f", "\ud83d\ude0f", "\ud83d\udc72", "\ud83d\udc73",
        "\ud83d\udc6e", "\ud83d\udc77", "\ud83d\udc82", "\ud83d\udc76", "\ud83d\udc66", "\ud83d\udc67", "\ud83d\udc68", "\ud83d\udc69",
        "\ud83d\udc74", "\ud83d\udc75", "\ud83d\udc71", "\ud83d\udc7c", "\ud83d\udc78", "\ud83d\ude3a", "\ud83d\ude38", "\ud83d\ude3b",
        "\ud83d\ude3d", "\ud83d\ude3c", "\ud83d\ude40", "\ud83d\ude3f", "\ud83d\ude39", "\ud83d\udc80", "\ud83d\udc7d", "\ud83d\udca9",
        "\ud83d\udd25", "\u2728\ufe0f", "\ud83c\udf1f", "\ud83d\udca2", "\ud83d\udca6", "\ud83d\udca7", "\ud83d\udca4", "\ud83d\udca8",
        "\ud83d\udc42", "\ud83d\udc40", "\ud83d\udc43", "\ud83d\udc45", "\ud83d\udc44", "\ud83d\udc4d", "\ud83d\udc4e", "\ud83d\udc4c",
        "\ud83d\udc4a", "\u270a\ufe0f", "\u270c\ufe0f", "\ud83d\udc4b", "\ud83d\ude4b", "\ud83d\udc50", "\ud83d\udc46", "\ud83d\udc47",
        "\ud83d\udc49", "\ud83d\udc48", "\ud83d\ude4c", "\u261d\ufe0f", "\ud83d\ude4f", "\ud83d\udc4f", "\ud83d\udcaa", "\ud83d\udc83",
        "\ud83d\udc6b", "\ud83d\udc8f", "\ud83d\udc91", "\ud83d\udc6f", "\ud83d\udc85", "\ud83d\ude4d", "\ud83c\udfa9", "\ud83d\udc51",
        "\ud83d\udc52", "\ud83d\udc5f", "\ud83d\udc61", "\ud83d\udc60", "\ud83d\udc62", "\ud83d\udc55", "\ud83d\udc54", "\ud83d\udc57",
        "\ud83d\udc58", "\ud83d\udc59", "\ud83d\udcbc", "\ud83d\udc5c", "\ud83c\udf80", "\ud83c\udf02", "\ud83d\udc84", "\ud83d\udc9b",
        "\ud83d\udc99", "\ud83d\udc9c", "\ud83d\udc9a", "\u2764\ufe0f", "\ud83d\udc94", "\ud83d\udc97", "\ud83d\udc93", "\ud83d\udc96",
        "\ud83d\udc9e", "\ud83d\udc98", "\ud83d\udc8c", "\ud83d\udc8b", "\ud83d\udc8d", "\ud83d\udc8e"
    ],
    [ // nature
        "\ud83d\udc36", "\ud83d\udc3a", "\ud83d\udc31", "\ud83d\udc2d", "\ud83d\udc39", "\ud83d\udc30", "\ud83d\udc38", "\ud83d\udc2f",
        "\ud83d\udc28", "\ud83d\udc3b", "\ud83d\udc37", "\ud83d\udc2e", "\ud83d\udc17", "\ud83d\udc35", "\ud83d\udc12", "\ud83d\udc34",
        "\ud83d\udc11", "\ud83d\udc18", "\ud83d\udc27", "\ud83d\udc26", "\ud83d\udc25", "\ud83d\udc14", "\ud83d\udc0d", "\ud83d\udc1b",
        "\ud83d\udc19", "\ud83d\udc1a", "\ud83d\udc20", "\ud83d\udc1f", "\ud83d\udc2c", "\ud83d\udc33", "\ud83d\udc0e", "\ud83d\udc21",
        "\ud83d\udc2b", "\ud83d\udc29", "\ud83d\udc3e", "\ud83d\udc90", "\ud83c\udf38", "\ud83c\udf37", "\ud83c\udf40", "\ud83c\udf39",
        "\ud83c\udf3b", "\ud83c\udf3a", "\ud83c\udf41", "\ud83c\udf43", "\ud83c\udf42", "\ud83c\udf3e", "\ud83c\udf35", "\ud83c\udf34",
        "\ud83c\udf31", "\ud83c\udf19", "\u2b50\ufe0f", "\u2600\ufe0f", "\u2601\ufe0f", "\u26a1\ufe0f", "\u2614\ufe0f", "\u26c4\ufe0f",
        "\ud83c\udf00", "\ud83c\udf08", "\ud83c\udf0a"
    ],
    [ // objects
        "\ud83c\udf8d", "\ud83d\udc9d", "\ud83c\udf8e", "\ud83c\udf92", "\ud83c\udf93", "\ud83c\udf8f", "\ud83c\udf90", "\ud83c\udf83",
        "\ud83d\udc7b", "\ud83c\udf85", "\ud83c\udf84", "\ud83c\udf81", "\ud83c\udf89", "\ud83c\udf88", "\ud83c\udf8c", "\ud83c\udfa5",
        "\ud83d\udcf7", "\ud83d\udcfc", "\ud83d\udcbf", "\ud83d\udcc0", "\ud83d\udcbd", "\ud83d\udcbe", "\ud83d\udcbb", "\ud83d\udcf1",
        "\u260e\ufe0f", "\ud83d\udcde", "\ud83d\udce0", "\ud83d\udce1", "\ud83d\udcfa", "\ud83d\udcfb", "\ud83d\udd08", "\ud83d\udd14",
        "\ud83d\udce2", "\ud83d\udce3", "\ud83d\udd13", "\ud83d\udd12", "\ud83d\udd0f", "\ud83d\udd10", "\ud83d\udd11", "\ud83d\udd0e",
        "\ud83d\udca1", "\ud83d\udd0d", "\ud83d\udec0", "\ud83d\udebd", "\ud83d\udd28", "\ud83d\udeac", "\ud83d\udca3", "\ud83d\udd2b",
        "\ud83d\udc8a", "\ud83d\udc89", "\ud83d\udcb0", "\ud83d\udcb4", "\ud83d\udcb5", "\ud83d\udcf2", "\u2709\ufe0f", "\ud83d\udce9",
        "\ud83d\udce8", "\ud83d\udceb", "\ud83d\udcea", "\ud83d\udcec", "\ud83d\udced", "\ud83d\udcee", "\ud83d\udcdd", "\u2702\ufe0f",
        "\ud83d\udcd6", "\ud83c\udfa8", "\ud83c\udfac", "\ud83c\udfa4", "\ud83c\udfa7", "\ud83c\udfbc", "\ud83c\udfb5", "\ud83c\udfb6",
        "\ud83c\udfba", "\ud83c\udfb7", "\ud83c\udfb8", "\ud83d\udc7e", "\ud83c\udc04", "\ud83c\udfaf", "\ud83c\udfc8", "\ud83c\udfc0",
        "\u26bd\ufe0f", "\u26be\ufe0f", "\ud83c\udfbe", "\ud83c\udfb1", "\u26f3\ufe0f", "\ud83c\udfc1", "\ud83c\udfc6", "\ud83c\udfbf",
        "\u2615\ufe0f", "\ud83c\udf75", "\ud83c\udf76", "\ud83c\udf7a", "\ud83c\udf7b", "\ud83c\udf78", "\ud83c\udf74", "\ud83c\udf54",
        "\ud83c\udf5f", "\ud83c\udf5d", "\ud83c\udf5b", "\ud83c\udf71", "\ud83c\udf63", "\ud83c\udf59", "\ud83c\udf58", "\ud83c\udf5a",
        "\ud83c\udf5c", "\ud83c\udf72", "\ud83c\udf62", "\ud83c\udf61", "\ud83c\udf73", "\ud83c\udf5e", "\ud83c\udf66", "\ud83c\udf67",
        "\ud83c\udf70", "\ud83c\udf4e", "\ud83c\udf4a", "\ud83c\udf49", "\ud83c\udf53", "\ud83c\udf46", "\ud83c\udf45"
    ],
    [ // places
        "\ud83c\udfe0", "\ud83c\udfe1", "\ud83c\udfeb", "\ud83c\udfe2", "\ud83c\udfe3", "\ud83c\udfe5", "\ud83c\udfe6", "\ud83c\udfea",
        "\ud83c\udfe9", "\ud83c\udfe8", "\ud83d\udc92", "\u26ea\ufe0f", "\ud83c\udfec", "\ud83c\udf07", "\ud83c\udf06", "\ud83c\udfef",
        "\ud83c\udff0", "\u26fa\ufe0f", "\ud83c\udfed", "\ud83d\uddfc", "\ud83d\uddfb", "\ud83c\udf04", "\ud83c\udf05", "\ud83c\udf03",
        "\ud83d\uddfd", "\ud83c\udfa1", "\u26f2\ufe0f", "\ud83c\udfa2", "\ud83d\udea2", "\u26f5\ufe0f", "\ud83d\udea4", "\ud83d\ude80",
        "\u2708\ufe0f", "\ud83d\udcba", "\ud83d\ude89", "\ud83d\ude84", "\ud83d\ude85", "\ud83d\ude83", "\ud83d\ude8c", "\ud83d\ude99",
        "\ud83d\ude97", "\ud83d\ude95", "\ud83d\ude9a", "\ud83d\ude93", "\ud83d\ude92", "\ud83d\ude91", "\ud83d\udeb2", "\ud83d\udc88",
        "\ud83d\ude8f", "\ud83c\udfab", "\ud83d\udea5", "\u26a0\ufe0f", "\ud83d\udea7", "\ud83d\udd30", "\u26fd\ufe0f", "\u2668\ufe0f",
        "\ud83c\udfad", "\ud83c\uddef\ud83c\uddf5", "\ud83c\uddf0\ud83c\uddf7", "\ud83c\udde9\ud83c\uddea", "\ud83c\udde8\ud83c\uddf3", "\ud83c\uddfa\ud83c\uddf8", "\ud83c\uddeb\ud83c\uddf7", "\ud83c\uddea\ud83c\uddf8",
        "\ud83c\uddee\ud83c\uddf9", "\ud83c\uddf7\ud83c\uddfa", "\ud83c\uddec\ud83c\udde7"
    ],
    [ // symbols
        "\u0031\u20e3", "\u0032\u20e3", "\u0033\u20e3", "\u0034\u20e3", "\u0035\u20e3", "\u0036\u20e3", "\u0037\u20e3", "\u0038\u20e3",
        "\u0039\u20e3", "\u0030\u20e3", "\u0023\u20e3", "\u2b06\ufe0f", "\u2b07\ufe0f", "\u2b05\ufe0f", "\u27a1\ufe0f", "\u2197\ufe0f",
        "\u2196\ufe0f", "\u2198\ufe0f", "\u2199\ufe0f", "\u2935\ufe0f", "\u2934\ufe0f", "\ud83c\udd99", "\ud83c\udd92", "\ud83d\udcf6",
        "\ud83c\udfa6", "\ud83c\ude01", "\ud83c\ude2f", "\ud83c\ude33", "\ud83c\ude35", "\ud83c\ude50", "\ud83c\ude39", "\ud83c\ude3a",
        "\ud83c\ude36", "\ud83c\ude1a", "\ud83d\udebb", "\ud83d\udeb9", "\ud83d\udeba", "\ud83d\udebc", "\ud83d\udebe", "\u267f\ufe0f",
        "\ud83d\udead", "\ud83c\ude37", "\ud83c\ude38", "\ud83c\ude02", "\u3299\ufe0f", "\u3297\ufe0f", "\ud83d\udd1e", "\u26d4\ufe0f",
        "\u2733\ufe0f", "\u274e\ufe0f", "\u2734\ufe0f", "\ud83d\udc9f", "\ud83c\udd9a", "\ud83d\udcf3", "\ud83d\udcf4", "\ud83d\udca0",
        "\u27bf\ufe0f", "\ud83c\udfe7", "\ud83d\udcb2", "\u303d\ufe0f", "\u274c\ufe0f", "\u2b55\ufe0f", "\u2757\ufe0f", "\u2753\ufe0f",
        "\u2755\ufe0f", "\u2754\ufe0f", "\u2716\ufe0f", "\u2660\ufe0f", "\u2665\ufe0f", "\u2663\ufe0f", "\u2666\ufe0f", "\ud83d\udd31",
        "\ud83d\udd32", "\ud83d\udd33", "\u25fc\ufe0f", "\u25fb\ufe0f", "\u25fe\ufe0f", "\u25fd\ufe0f", "\u25aa\ufe0f", "\u25ab\ufe0f",
        "\u2b1c\ufe0f", "\u2b1b\ufe0f", "\u26ab\ufe0f", "\u26aa\ufe0f", "\ud83d\udd34", "\ud83d\udd35", "\ud83d\udd36", "\ud83d\udd37",
        "\ud83d\udd38", "\ud83d\udd39"
    ]
];

// helpers
function fromCp(cp) {
    if (cp > 0xFFFF) {
        var c = cp - 0x10000;
        return String.fromCharCode(0xD800 + (c >> 10), 0xDC00 + (c & 0x3FF));
    }
    return String.fromCharCode(cp) + "\ufe0f";
}

// First code point of a string (what two spellings of the same emoji share).
function keyOf(s) {
    var a = s.charCodeAt(0);
    if (a >= 0xD800 && a <= 0xDBFF && s.length > 1)
        return 0x10000 + ((a - 0xD800) << 10) + (s.charCodeAt(1) - 0xDC00);
    return a;
}

function bbmSet() {
    var out = [];
    for (var i = 0; i < bbm.length; i++) out.push({ ch: fromCp(bbm[i]) });
    return out;
}

// Everything in the Android 4.3 list that BBM does not already have, then the rest of the emoticon block.
function moreSet() {
    var have = {};
    for (var i = 0; i < bbm.length; i++) have[bbm[i]] = true;
    var out = [];
    for (var c = 0; c < categories.length; c++) {
        for (var j = 0; j < categories[c].length; j++) {
            var k = keyOf(categories[c][j]);
            if (have[k]) continue;
            have[k] = true;
            out.push({ ch: categories[c][j] });
        }
    }
    for (var d = 0; d < demoted.length; d++) {
        if (have[demoted[d]]) continue;
        have[demoted[d]] = true;
        out.push({ ch: fromCp(demoted[d]) });
    }
    for (var e = 0x1F600; e <= 0x1F64F; e++) {
        if (have[e]) continue;
        if (e >= 0x1F641 && e <= 0x1F644) continue;   // Unicode 7/8: the system font has no glyph (blank box)
        have[e] = true;
        out.push({ ch: fromCp(e) });
    }
    return out;
}

// moreEmoji: Settings > General > More Emoji.
function all(moreEmoji) {
    var out = bbmSet();
    if (moreEmoji) out = out.concat(moreSet());
    for (var i = 0; i < out.length; i++) out[i].image = imageFor(out[i].ch);
    return out;
}

// Twemoji file names are the hex code points joined by "-"; U+FE0F is left out unless it is a ZWJ sequence.
function imageFor(ch) {
    var keepVs = ch.indexOf("\u200d") >= 0;
    var parts = [];
    for (var i = 0; i < ch.length; i++) {
        var cp = keyOf(ch.substring(i));
        if (cp > 0xFFFF) i++;
        if (cp === 0xFE0F && !keepVs) continue;
        parts.push(cp.toString(16));
    }
    return "asset:///images/emoji/" + parts.join("-") + ".png";
}
