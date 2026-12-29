# SPDX-License-Identifier: MPL-2.0
# LUTE BOOK: ashtonwallen, 2026
"""LUTE BOOK's music as it was written: every strain by hand, its tune (S), its harmony (H) and, where a voice has
something of its own to say, that voice too (A alto, T tenor, B bass). tools/book.py realises the parts left open and
checks all of it.

Notes: a degree of the scale on the final G (minor: G A Bb C D Eb F; major: G A B C D E F#), ',' an octave down, "'"
up, then a length: w h q e s (whole, half, crotchet, quaver, semiquaver), a dot lengthens, the last length holds. 'x'
is the leading note under 1 (F#), '+' raises, '-' lowers, r rests, '?' is left to the realiser ('?*': to the end).
S and A count from G4, T from G3, B from G2. '|' marks a bar and is checked.
Harmony: numerals (capitals major, small minor), 6 the third in the bass, 4 a fourth held over (it falls to the third
in the next). Lengths after a colon."""

# name: (idiom, mode, section, beats a bar, {voices})
P, G, A, F, R, S = "pavane", "galliard", "almain", "fantasia", "ground", "song"
STRAINS = [
    # ---------------------------------------------------------------- pavanes
    ("pm_a1", P, "min", "A", 4, "5h 5q 4q | 3h 2h | 3q 4 5 3 | 2w | 5h 4q 3q | 4q. 3e 2h | 1h xh | 1w",
     "i:h III:q VII:q | i:h V:h | i:q VII:q III:q VI:q | V:w | III:h VII:q i:q | iv:h V6:h | i:q V4:q V:h | i:w"),
    ("pm_a2", P, "min", "A", 4, "1h. 2q | 3h 2h | 1q 2 3 4 | 5w | 6q. 5e 4h | 5q. 4e 3h | 2q. 1e 1q x | 1w",
     "i:h. V:q | III:h VII:h | VI:q VII:q i:q iv:q | V:w | iv:h VII:h | III:h VI:h | ii6:h V4:q V:q | i:w"),
    ("pm_a3", P, "min", "A", 4, "5q. 4e 3q 2q | 1h 5h | 6h 5h | 4q 3 2h | 3q. 4e 5q 3q | 4q 3 2 1 | 2q 1h xq | 1w",
     "i:h i6:q V:q | VI:h III:h | iv:h i6:h | VII:q III:q V:h | i:h III:q VI:q | iv:q i6:q V6:q i:q | ii6:q iv:q V4:q V:q | i:w"),
    ("pm_a4", P, "min", "A", 4, "3h 3q 2q | 1h 4h | 4q 3 5 4 | 3w | 5q. 4e 3q 5 | 6h 4h | 3q 1h xq | 1w",
     "i:h III:q V6:q | i:h iv:h | VII:q i:q III:q VII:q | III:w | i:h VI:q i:q | iv:h VII:h | VI:q iv:q V4:q V:q | i:w"),
    ("pm_a5", P, "min", "A", 4, "5h. 5q | 6h 4h | 5h 3h | 4h 2h | 3h 5q 4q | 3q 2 1 3 | 2q. 1e 1q x | 1w",
     "i:h. III:q | iv:h VII:h | III:h i:h | iv:h V:h | i:h III:q VII:q | i:q V6:q VI:q i:q | ii6:h V4:q V:q | i:w"),
    ("pm_b1", P, "min", "B", 4, "5h 5q 6q | 5h 4h | 3q 4 5 4 | 3h 2h | 4h 4q 5q | 3h. 2q | 1h. 1q | 2w",
     "III:h III:q iv:q | III:h VII:h | i:q VII:q III:q VII:q | i:h V:h | VII:h VII:q III:q | VI:h i6:q V6:q | i:h iv6:h | V:w"),
    ("pm_b2", P, "min", "B", 4, "3h 4h | 5h. 4q | 3q 2 3 4 | 2w | 5h 6q 5q | 4q 3 4 5 | 3h 2h | 3w",
     "III:h VII:h | III:h III:q VII:q | VI:q VII:q i:q iv:q | V:w | III:h iv:q III:q | iv:q i:q VII:q III:q | VI:q VII4:q VII:h | III:w"),
    ("pm_b3", P, "min", "B", 4, "5q 5 6 6 | 5h 3h | 4q 4 5 5 | 4h 2h | 3q 4 5 6 | 5q. 4e 3q 4q | 3h 1h | 2w",
     "i:q III:q VI:q iv:q | III:h i:h | iv:q VII:q III:q i:q | VII:h V:h | i:q VII:q III:q iv:q | III:h VI:q iv:q | i:h iv6:h | V:w"),
    ("pm_c1", P, "min", "C", 4, "5w | 5h 4h | 4h 3h | 2w | 3q 4 5 3 | 4q 2 3 1 | 2q 1h xq | 1w",
     "i:w | v6:h VII:h | iv6:h VI:h | V:w | i:q VII:q III:q i:q | iv:q V:q i:q VI:q | ii6:q iv:q V4:q V:q | I:w"),
    ("pm_c2", P, "min", "C", 4, "1q 2 3 1 | 2q 3 4 2 | 3q 4 5 3 | 4h. 4q | 5q. 4e 3q 5q | 4q 3 2 1 | 1h xh | 1w",
     "i:q V:q i:q VI:q | VII:q i:q VII:q V:q | i:q VII:q III:q VI:q | iv:h VII:h | III:h VI:q i:q | iv:q i6:q V6:q i:q | iv:q V4:q V:h | I:w"),
    ("pm_c3", P, "min", "C", 4, "5h 6q 5q | 7h 5h | 6q. 5e 4h | 5w | 5q 4 3 2 | 4q 3 2 1 | 2q. 1e 1q x | 1w",
     "i:h iv:q i:q | VII:h III:h | iv:h VII:h | III:w | i:q VII6:q i:q V:q | iv:q i6:q V6:q i:q | ii6:h V4:q V:q | I:w"),
    ("pM_a1", P, "maj", "A", 4, "3h 3q 4q | 5h. 4q | 3q 2 1 2 | 2w | 5h 6q 5q | 4q. 3e 2h | 1h xh | 1w",
     "I:h vi:q ii:q | V:h I:q IV:q | I:q V:q vi:q II:q | V:w | I:h IV:q I:q | ii:h V:h | vi:q V4:q V:h | I:w"),
    ("pM_a2", P, "maj", "A", 4, "5h 5q 5 | 6h 5h | 4q 3 4 5 | 3w | 6h 5q 4q | 3q. 4e 5q 3q | 2q. 1e 1q x | 1w",
     "I:h V:q I:q | IV:h I:h | ii:q vi:q IV:q V:q | I:w | IV:h I:q ii:q | vi:h iii:q vi:q | ii6:h V4:q V:q | I:w"),
    ("pM_a3", P, "maj", "A", 4, "1h 2q 3q | 4h 3h | 5q 4 3 2 | 3h 2h | 5h 5q 4q | 3q 4 5 6 | 5q 1h xq | 1w",
     "I:h V:q I:q | ii:h I:h | iii:q IV:q I:q V6:q | I:h V:h | I:h iii:q ii6:q | I:q IV:q I:q IV:q | I:q IV:q V4:q V:q | I:w"),
    ("pM_b1", P, "maj", "B", 4, "2h 2q 3q | 4h 3h | 2q 3 4 2 | 3w | 5h 5q 6q | 5q +4 5 3 | 5h +4h | 5w",
     "V:h V6:q I:q | IV:h I:h | V:q vi:q ii:q V:q | vi:w | I:h I6:q IV:q | V:q II6:q V:q vi:q | V:q II4:q II:h | V:w"),
    ("pM_b2", P, "maj", "B", 4, "5h 4h | 3h. 3q | 4q 5 6 5 | 4w | 3q 3 4 4 | 5q. 4e 3q 1q | 3h 1h | 2w",
     "I:h VII:h | I:h vi:h | IV:q I:q IV:q I:q | IV:h VII:h | I:q vi:q ii:q IV:q | I:h vi:q IV:q | I:h IV6:h | V:w"),
    ("pM_c1", P, "maj", "C", 4, "5q. 4e 3q 5q | 6q. 5e 4q 6q | 5q 4 3 2 | 3w | 1q 2 3 4 | 5q 6 5 3 | 2q. 1e 1q x | 1w",
     "I:h vi:q I:q | IV:h ii:q vi:q | iii:q IV:q I:q V:q | vi:w | I:q V6:q I:q ii6:q | I6:q IV:q I:q vi:q | ii6:h V4:q V:q | I:w"),
    ("pM_c2", P, "maj", "C", 4, "3h 4q 5q | 6h 5h | 5q 4 4 3 | 3q 2 2h | 5q 5 4 4 | 3q 3 2 2 | 1h xh | 1w",
     "vi:h IV:q I:q | IV:h I:h | iii:q IV:q ii:q vi:q | vi:q ii:q V:h | I:q iii:q IV:q ii:q | I:q vi:q ii:q V6:q | I:q V4:q V:h | I:w"),
    # -------------------------------------------------------------- galliards (a hemiola into each cadence)
    ("gm_a1", G, "min", "A", 3, "5q 5 5 | 6q. 5e 4q | 5q 4 3 | 2h. | 5q. 4e 3q | 2q 1 1h xh | 1h.",
     "i:h III:q | iv:h VII:q | III:q VII6:q i:q | V:h. | III:h VI:q | ii6:q iv:q V4:h V:h | i:h."),
    ("gm_a2", G, "min", "A", 3, "1q 1 2 | 3q. 2e 1q | 2q 3 4 | 5h. | 6q. 5e 4q | 3q 1 1h xh | 1h.",
     "i:h V:q | i:h VI:q | V:q i:q iv:q | V:h. | iv:h VII:q | i:q iv:q V4:h V:h | i:h."),
    ("gm_a3", G, "min", "A", 3, "5q. 4e 3q | 4q. 3e 2q | 3q 2 1 | 2h. | 5q. 6e 5q | 3q 2e 1e 1h xh | 1h.",
     "i:h VI:q | VII:h V:q | i:q V6:q i:q | V:h. | i:h III:q | VI:q ii6:q V4:h V:h | i:h."),
    ("gm_b1", G, "min", "B", 3, "3q 4 5 | 5q. 4e 5q | 4q 3 2 | 3h. | 5q 6 5 | 4q 3 3h 2h | 3h.",
     "III:q VII:q III:q | III:h i:q | iv:q VI:q VII:q | III:h. | i:q iv:q i:q | iv:q VI:q VII4:h VII:h | III:h."),
    ("gm_b2", G, "min", "B", 3, "4q 4 4 | 5q. 4e 3q | 4q 5 6 | 5h. | 4q. 3e 2q | 3q 4 3h 1h | 2h.",
     "VII:h iv:q | III:h i:q | VII:q III:q iv:q | III:h. | VII:h V:q | i:q VII:q i:h iv6:h | V:h."),
    ("gm_b3", G, "min", "B", 3, "5q 5 4 | 3q. 4e 5q | 6q 5 4 | 5h. | 3q 3 2 | 1q 2 3 | 1h. | 2h.",
     "i:h VII:q | VI:h III:q | iv:q III:q VII:q | III:h. | i:h V6:q | i:q V:q i:q | iv6:h. | V:h."),
    ("gm_c1", G, "min", "C", 3, "5q. 4e 5q | 4q. 3e 4q | 3q. 2e 3q | 2h. | 3q 4 5 | 2q 1 1h xh | 1h.",
     "i:h III:q | VII:h VII6:q | VI:h i:q | V:h. | i:q VII:q III:q | ii6:q iv:q V4:h V:h | I:h."),
    ("gm_c2", G, "min", "C", 3, "1q 2 3 | 2q. 3e 4q | 3q 4 5 | 4h. | 6q 5 4 | 3q 1 1h xh | 1h.",
     "i:q V:q i:q | VII:h iv:q | III:q VII:q III:q | VII:h. | iv:q i6:q iv:q | i:q iv:q V4:h V:h | I:h."),
    ("gm_c3", G, "min", "C", 3, "5q 5 6 | 7q. 6e 5q | 6q 5 4 | 5h. | 5q 4 3 | 2q 1 1h xh | 1h.",
     "i:h iv:q | III:h i:q | iv:q III:q VII:q | III:h. | i:q VII6:q i:q | ii6:q iv:q V4:h V:h | I:h."),
    ("gM_a1", G, "maj", "A", 3, "3q 3 4 | 5q. 4e 3q | 4q 3 2 | 3h. | 5q 5 6 | 3q 1 1h xh | 1h.",
     "I:h IV:q | I:h vi:q | ii:q I6:q V:q | I:h. | I:h IV:q | vi:q IV:q V4:h V:h | I:h."),
    ("gM_a2", G, "maj", "A", 3, "5q 3 5 | 6q. 5e 4q | 5q 4 3 | 2h. | 3q 4 5 | 2q 1 1h xh | 1h.",
     "I:q vi:q iii:q | IV:h ii:q | I:q ii6:q I:q | V:h. | I:q IV:q I:q | ii:q vi:q V4:h V:h | I:h."),
    ("gM_a3", G, "maj", "A", 3, "1q 3 5 | 4q. 3e 2q | 3q 5 3 | 5h. | 5q. 4e 3q | 2q 1 1h xh | 1h.",
     "I:h I6:q | ii:h V:q | I:q iii:q vi:q | V:h. | I:h vi:q | ii6:q IV:q V4:h V:h | I:h."),
    ("gM_b1", G, "maj", "B", 3, "2q 2 3 | 4q. 3e 2q | 3q 4 5 | 3h. | 6q 6 5 | 6q 5 5h +4h | 5h.",
     "V:h I:q | ii:h V:q | I:q IV:q I:q | vi:h. | IV:h I:q | ii:q V:q II4:h II:h | V:h."),
    ("gM_b2", G, "maj", "B", 3, "5q 6 5 | 4q. 3e 4q | 3q 4 3 | 2h. | 5q. 4e 3q | 4q 3 2 | 1h. | 2h.",
     "I:q IV:q I:q | VII:h ii:q | I:q IV:q vi:q | V:h. | I:h vi:q | ii:q I6:q V6:q | IV6:h. | V:h."),
    ("gM_c1", G, "maj", "C", 3, "1q 2 3 | 2q 3 4 | 3q 4 5 | 6h. | 5q. 4e 3q | 2q 1 1h xh | 1h.",
     "I:q V:q I:q | V:q vi:q IV:q | I:q IV:q I:q | IV:h. | I:h vi:q | ii6:q IV:q V4:h V:h | I:h."),
    ("gM_c2", G, "maj", "C", 3, "5q. 6e 5q | 3q. 4e 3q | 6q. 5e 4q | 5h. | 4q. 3e 2q | 3q 1 1h xh | 1h.",
     "I:h I6:q | vi:h I:q | IV:h ii:q | I:h. | ii:h V:q | vi:q IV:q V4:h V:h | I:h."),
    # ---------------------------------------------------------------- almains
    ("am_a1", A, "min", "A", 4, "5q 5 5e 4 3 4 | 5q 3 5h | 4q 4 4e 3 2 3 | 4q 2 4h | 3q 4 5 6 | 5e 4 3q 4h | 2q. 1e 1q x | 1w",
     "i:h III:h | III:h i:h | VII:w | VII:h iv:h | i:q VII:q III:q iv:q | III:q VI:q iv:h | ii6:h V4:q V:q | i:w"),
    ("am_a2", A, "min", "A", 4, "1q 2 3 1 | 2q 2 2h | 3q 4 5 3 | 4q 4 4h | 5e 4 3 2 3q 4 | 5q 3 4 2 | 3e 2 1h xq | 1w",
     "i:q V:q i:q VI:q | VII:h V:h | i:q VII:q III:q VI:q | iv:h VII:h | i:h VI:q iv:q | III:q i:q iv:q V:q | i:q iv:q V4:q V:q | i:w"),
    ("am_b1", A, "min", "B", 4, "5q. 4e 5q 6 | 5q 4 3h | 4q. 3e 4q 5 | 4q 3 2h | 5q 5e 4 3q 3 | 4q 4e 3 2q 2 | 3q 1h xq | 1w",
     "III:h i:q iv:q | III:q VII:q i:h | VII:h iv:q III:q | VII:q i:q V:h | i:h VI:q i:q | VII:h V:q V6:q | i:q iv:q V4:q V:q | i:w"),
    ("am_b2", A, "min", "B", 4, "3e 4 5q 5 5 | 6q 5 4h | 2e 3 4q 4 4 | 5q 4 3h | 3q 3e 4 5q 3 | 4q 2e 3 4q 2 | 3e 2 1h xq | 1w",
     "III:h i:h | iv:q III:q VII:h | VII:h iv:h | III:q VII:q VI:h | VI:h III:q i:q | iv:q VII:q VII6:q V:q | i:q iv:q V4:q V:q | i:w"),
    ("aM_a1", A, "maj", "A", 4, "3q 3e 4 5q 5 | 6q 5 4 3 | 4q 4e 3 2q 4 | 3q 2e 1 2h | 3q 3e 4 5q 5 | 6q 4 5 3 | 2q 1h xq | 1w",
     "I:h I:q V:q | vi:q iii:q IV:q I:q | ii:h V:q ii6:q | vi:q ii:q V:h | I:h I6:q I:q | IV:q ii:q V:q vi:q | ii:q vi:q V4:q V:q | I:w"),
    ("aM_a2", A, "maj", "A", 4, "5q 5e 4 3q 5 | 4q 4e 3 2q 4 | 3e 2 1 2 3q 4 | 5w | 6q 6e 5 4q 6 | 5q 5e 4 3q 5 | 4e 3 2 1 1q x | 1w",
     "I:h vi:q I:q | ii:h V:q IV:q | I:h vi:q IV:q | I:h V:h | IV:h ii:q IV:q | I:h vi:q I:q | ii:h V4:q V:q | I:w"),
    ("aM_b1", A, "maj", "B", 4, "2q 2e 3 4q 2 | 3q 3e 4 5h | 4q 4e 5 6q 4 | 5w | 5e 6 5 4 3q 3 | 4e 5 4 3 2q 2 | 3e 2 1h xq | 1w",
     "V:h IV:q V:q | I:h I6:h | ii:h IV:q ii:q | V:w | I:h vi:h | ii:h V:h | I:q IV:q V4:q V:q | I:w"),
    ("aM_b2", A, "maj", "B", 4, "5q 3 4e 3 2q | 3q 1 2h | 5q 3 4e 5 6q | 5q. 4e 3h | 6q 4 5e 4 3q | 4q 2 3e 2 1q | 2q 1h xq | 1w",
     "I:q vi:q IV:q V:q | I:q vi:q V:h | I:q vi:q ii:q IV:q | I:h vi:h | IV:q ii:q V:q I:q | ii:q V:q I:q vi:q | ii6:q IV:q V4:q V:q | I:w"),
    # ------------------------------------------------------------------ songs
    ("sm_a1", S, "min", "A", 3, "5h 3q | 4h 2q | 3q 2 1 | 2h. | 5h 6q | 5q 4 3 | 2q. 1e xq | 1h.",
     "i:h VI:q | VII:h V:q | i:q V6:q i:q | V:h. | III:h iv:q | i:q iv:q i6:q | ii6:q V:h | i:h."),
    ("sm_a2", S, "min", "A", 3, "1q 5, 1 | 2h 3q | 4q. 3e 2q | 3h. | 5q 4 3 | 4h 5q | 3q 2h | 1h.",
     "i:h VI:q | VII:h III:q | VII:h V:q | i:h. | III:q iv:q VI:q | iv:h III:q | i:q V4:q V:q | i:h."),
    ("sm_b1", S, "min", "B", 3, "5h 5q | 7h 6q | 5q. 4e 3q | 4h. | 3q 4 5 | 4q 3 2 | 1q 2 x | 1h.",
     "III:h III6:q | VII:h iv:q | III:h VI:q | VII:h. | i:q VII:q III:q | iv:q i6:q V6:q | i:q V:h | i:h."),
    ("sm_b2", S, "min", "B", 3, "3h 4q | 5h 3q | 6q. 5e 4q | 5h. | 5q 3 5 | 4q 2 4 | 3q 2h | 1h.",
     "VI:h VII:q | III:h i:q | iv:h VII:q | III:h. | i:q VI:q III:q | VII:h VII6:q | i:q V4:q V:q | i:h."),
    ("sm4_a", S, "min", "A", 4, "1q 3 2 1 | 5h 4h | 3q 5 4 3 | 2w | 4q 3 4 5 | 3q 2 1h | 2q. 1e 1q x | 1w",
     "i:q VI:q V:q i:q | III:h VII:h | i:q III:q VII:q i:q | V:w | iv:q i6:q VII:q III:q | i:q V6:q i:h | ii6:h V4:q V:q | i:w"),
    ("sm4_b", S, "min", "B", 4, "5q 5 6 5 | 4q 4 5 4 | 3q 4 5 3 | 2w | 5q 5 6 5 | 4q 3 2 1 | 3q 2q. 1e xq | 1w",
     "III:q i:q iv:q III:q | VII:q iv:q III:q VII:q | VI:q VII:q III:q i:q | V:w | i:q III:q iv:q i6:q | iv:q i6:q V6:q i:q | VI:q ii6:q V:h | i:w"),
    ("sM_a", S, "maj", "A", 3, "5q. 4e 3q | 1h 2q | 3q 4 5 | 2h. | 6q. 5e 4q | 3h 5q | 3q 2h | 1h.",
     "I:h vi:q | IV:h V:q | I:q IV:q I:q | V:h. | IV:h ii:q | vi:h iii:q | I:q V4:q V:q | I:h."),
    ("sM_b", S, "maj", "B", 3, "2q 3 4 | 5h 3q | 6q 5 4 | 5h. | 3q. 4e 5q | 4q 3 2 | 3q 2h | 1h.",
     "V:q I:q IV:q | I:h vi:q | IV:q I:q ii:q | V:h. | vi:h I:q | ii:q I6:q V:q | I:q V4:q V:q | I:h."),
    ("sM4_a", S, "maj", "A", 4, "3h 5q 3 | 4q. 3e 2h | 3q 1 2 3 | 2w | 5h 6q 5 | 4q 3 2 3 | 3q 2q. 1e xq | 1w",
     "I:h iii:q vi:q | ii:h V:h | I:q vi:q V:q I:q | V:w | I:h IV:q I:q | ii:q I6:q V:q I:q | vi:q ii6:q V:h | I:w"),
    ("sM4_b", S, "maj", "B", 4, "5q 5 4 3 | 4q 4 3 2 | 3q 4 5 1 | 2w | 5q 6 5 3 | 4q 5 4 2 | 3q 2q. 1e xq | 1w",
     "I:q iii:q IV:q I:q | ii:q IV:q I:q V:q | vi:q IV:q I:q IV:q | V:w | I:q IV:q I:q vi:q | ii:q V:q ii6:q V:q | I:q ii6:q V:h | I:w"),
]
# ------------------------------------------------------------------- grounds: a bass that comes round, its descants
def ground(name, mode, beats, h, tunes):
    for i, s in enumerate(tunes):
        STRAINS.append(("%s_%d" % (name, i + 1), R, mode, chr(65 + i), beats, s, h))
ground("r1", "min", 4, "i:w | VII:w | i:w | V:w | III:w | VII:w | i:h V4:q V:q | i:w", [
    "5h 3h | 4h 2h | 5h 3h | 2w | 5h 3h | 4h 2h | 3q 1h xq | 1w",
    "1h 3h | 4h 2h | 1h 3h | 2h xh | 3h 5h | 4h. 2q | 1h. xq | 1w",
    "5q 5 5 3 | 4q 4 2 4 | 3q 3 1 3 | 2q 2 x 2 | 5q 3 5 3 | 4q 2 4 2 | 1q 3 1 x | 1w",
    "3h 1h | 2h 4h | 3h 1h | 2h 5h | 5q. 4e 3h | 4q. 3e 2h | 3q 1h xq | 1w"])
ground("r2", "min", 3, "III:h. | VII:h. | i:h. | V:h. | III:h. | VII:h. | i:q V4:q V:q | i:h.", [
    "3q 4 5 | 4h 2q | 3h 1q | 2h. | 5h 3q | 4q. 3e 2q | 1h xq | 1h.",
    "5q. 4e 3q | 4q 5 4 | 3q. 2e 1q | 2h xq | 3q 4 5 | 4q 3 2 | 3q 2h | 1h.",
    "5h 5q | 4h 4q | 3h 3q | 2h 2q | 3h 5q | 4h 2q | 1h xq | 1h."])
ground("r3x", "min", 3, "i:h. | V:h. | i:h. | VII:h. | III:h. | VII:h. | i:h. | V:h.", [
    "3h 5q | 5h 4q | 3h 1q | 2h 4q | 5h 3q | 4h 2q | 3q. 2e 1q | 2h.",
    "5q 5 3 | 2q x 2 | 1q 5 3 | 4q 2 4 | 3q 5 3 | 2q 4 2 | 1q 3 1 | 2h.",
    "5h 3q | 2h 5q | 3h. | 4h. | 5h 3q | 4h 2q | 3h 1q | 2h."])
ground("r3y", "min", 3, "i:h. | V:h. | i:h. | VII:h. | III:h. | VII:h. | i:q V4:q V:q | i:h.", [
    "3h 5q | 5h 4q | 3h 1q | 2h 4q | 5q 6 5 | 4q 3 2 | 3q 2h | 1h.",
    "5q 5 3 | 2q x 2 | 1q 5 3 | 4q 2 4 | 3q 5 3 | 4q. 3e 2q | 1h xq | 1h.",
    "5h 3q | 2h 5q | 3h. | 4h. | 5h 3q | 4h 2q | 1h xq | 1h."])
ground("r4", "maj", 4, "I:h IV:h | V:h I:h | I:h IV:h | V:h I:h | I:h IV:h | V:h I:h | I:h IV:h | V4:q V:q I:h", [
    "5h 6h | 5q 4 3h | 3h 4h | 2h 3h | 5q 5 6 6 | 5q 4 3 1 | 3q 5 6 4 | 2h 1h",
    "1q 3 4 6 | 5q 2 3 1 | 3q 1 1 4 | 2q x 1h | 3q 5 6 4 | 2q 5 3h | 5q 3 4 4 | 2h 1h",
    "3h 4h | 2h 3h | 5h 6h | 5q 2 3h | 5q 3 4 6 | 5q. 4e 3h | 5h 4h | 2h 1h"])
ground("r5", "maj", 4, "I:w | IV:w | I:w | V:w | I:w | IV:w | I:h V4:q V:q | I:w", [
    "3h 5h | 6h 4h | 5h 3h | 2w | 1h 3h | 4h 6h | 5q 3 2h | 1w",
    "5q. 4e 3q 5 | 6q. 5e 4q 6 | 5q 4 3 1 | 2h xh | 3q 4 5 3 | 4q 5 6 4 | 3q 1h xq | 1w",
    "1h 3h | 4h 6h | 5h 3h | 2h 5h | 3h 1h | 1h 4h | 3h 2h | 1w"])
# ----------------------------------------------------------------- fantasias: points in three voices
def fant(name, mode, sec, s, a, b, h):
    STRAINS.append((name, F, mode, sec, 4, s, h, {"A": a, "T": "r*", "B": b}))
fant("fm_1", "min", "A", "rw | rw | 5,h 1q. 7,e | 6,q 7, 1h | 3q. 4e 5h | 5q 6 5 4 | 3q 1h xq | 1w",
     "1,h 5,q. 4,e | 3,q 4, 5,h | ?*", "rw | rw | rw | rw | 1h 5q. 4e | 3q 4 5h | ?*",
     "i:w | i:q iv:q v:h | III:h i:h | VI:q VII:q i:h | i:h V:h | i6:q iv:q V:h | VI:q iv:q V4:q V:q | i:w")
fant("fm_2", "min", "A", "1h 1q 1 | 2q 3e 4 5h | 3h 3q 5q | 3q 3 4h | 5h 3q 6q | 4q 3 2h | 5h 5q 5 | 6h 4h | 3q 1h xq | 1w",
     "rw | rw | 5,h 5,q 5, | 6,q 7,e 1e 2h | ?*", "rw | rw | rw | rw | 1h 1q 1 | 2q 3e 4 5h | ?*",
     "i:w | V:q i:q v:h | III:h i:q III:q | VI:q III:q VII:h | i:h i:q VI6:q | VII6:q III:q V:h | III:h i:h | iv:h VII:h | VI:q iv:q V4:q V:q | i:w")
fant("fm_3", "min", "A", "5h 3q. 4e | 5q 6 5h | 3h. 1q | 5q 4 3h | 2h 3h | 5q 1 2h | 3q 1h xq | 1w",
     "rw | rw | 1h 6,q. 7,e | 1q 2 1h | ?*", "rw | rw | rw | rw | 5h 3q. 4e | 5q 6 5h | ?*",
     "i:w | i:q iv:q i:h | i:h VI:q iv:q | i:q VII:q i:h | V:h III:h | v:q VI:q V:h | i:q iv:q V4:q V:q | i:w")
fant("fm_m1", "min", "B", "5q. 4e 3q 4 | 5h 4h | 4q. 3e 2q 3 | 4h 3h | 3q 4 5 6 | 5q. 4e 3h | 2q 1h xq | 1w", "?*", "?*",
     "i:h i6:q iv:q | III:h VII:h | VII:h VII6:q III:q | iv:h VI:h | i:q VII:q III:q iv:q | III:h VI:h | ii6:q iv:q V4:q V:q | I:w")
fant("fm_m2", "min", "B", "1h 2h | 3h 4h | 5q. 4e 3q 2 | 3h 2h | 6h 5h | 4h 3h | 2q 1h xq | 1w", "?*", "?*",
     "i:h V:h | III:h iv:h | III:h i:q V:q | i:h V:h | VI:h III:h | iv:h i6:h | ii6:q iv:q V4:q V:q | I:w")
fant("fM_1", "maj", "A", "rw | rw | 5,h xq 1 | 2h 3q 2 | 3h 5q 6 | 5q 2 1 2 | 3q 1h xq | 1w",
     "1,h 3,q 4, | 5,h 6,q 5, | ?*", "rw | rw | rw | rw | 1h 3q 4 | 5h 6q 5 | ?*",
     "I:h I6:q IV:q | I:h IV:q I:q | I:h V:q vi:q | V:h I:q V:q | I:h I6:q IV:q | V:h vi:q V:q | I:q IV:q V4:q V:q | I:w")
fant("fM_2", "maj", "A", "5q 5e 4 3q 1 | 4e 3 2 1 2h | 3h 1q 4q | 2h 3q 1 | 2h 5q 3 | 6q 4 4h | 2q 1h xq | 1w",
     "rw | rw | 1q 1e x 6,q 4, | xe 6, 5, 4, 5,h | ?*", "rw | rw | rw | rw | 5q 5e 4 3q 1 | 4e 3 2 1 2h | ?*",
     "I:h vi:q I:q | IV:q ii:q V:h | I:h vi:q ii:q | V:h I:h | V:h I6:q I:q | IV:q ii:q ii:h | V6:q I:q V4:q V:q | I:w")
fant("fM_m1", "maj", "B", "5q. 4e 3q 5 | 4q 3 2h | 6q. 5e 4q 6 | 5q 4 3h | 3q 4 5 3 | 4q. 3e 2h | 3q 1h xq | 1w", "?*", "?*",
     "I:h vi:q iii:q | IV:q I:q V:h | IV:h ii:q vi:q | iii:q IV:q I:h | vi:q IV:q I:q vi:q | ii:h V:h | I:q IV:q V4:q V:q | I:w")
fant("fM_m2", "maj", "B", "3h 4h | 5q. 4e 3h | 2h 3h | 4q. 3e 2h | 5h 6h | 5q 4 3 2 | 2q 1h xq | 1w", "?*", "?*",
     "I:h IV:h | I:h vi:h | V:h I:h | ii:h V:h | I:h IV:h | iii:q IV:q I:q V:q | ii6:q IV:q V4:q V:q | I:w")
