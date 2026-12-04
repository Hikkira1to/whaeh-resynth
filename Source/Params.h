#pragma once

// Single source of truth for parameter IDs.
// X-macro: used to declare the ID constants and the cached raw-value pointers.
#define WR_PARAMS(X) \
    X(posA) X(posB) X(morph) X(octave) X(fine) X(uniVoices) X(uniDetune) X(uniSpread) X(sub) X(noise) \
    X(aAtk) X(aDec) X(aSus) X(aRel) \
    X(fType) X(fCut) X(fRes) X(fEnv) X(fKey) \
    X(eAtk) X(eDec) X(eSus) X(eRel) \
    X(l1Shape) X(l1Rate) X(l1Amt) X(l1Dest) X(l2Shape) X(l2Rate) X(l2Amt) X(l2Dest) \
    X(master) \
    X(dist_on) X(dist_type) X(dist_drive) X(dist_tone) X(dist_mix) \
    X(phs_on) X(phs_rate) X(phs_depth) X(phs_fb) X(phs_mix) \
    X(fln_on) X(fln_rate) X(fln_depth) X(fln_fb) X(fln_mix) \
    X(cho_on) X(cho_rate) X(cho_depth) X(cho_mix) \
    X(eq_on) X(eq_low) X(eq_mid) X(eq_midf) X(eq_high) \
    X(cmp_on) X(cmp_thr) X(cmp_ratio) X(cmp_atk) X(cmp_rel) X(cmp_gain) X(cmp_mix) \
    X(dly_on) X(dly_time) X(dly_sync) X(dly_fb) X(dly_tone) X(dly_pp) X(dly_mix) \
    X(rev_on) X(rev_size) X(rev_damp) X(rev_width) X(rev_mix)

namespace pid
{
#define X(n) inline constexpr const char* n = #n;
WR_PARAMS (X)
#undef X
} // namespace pid
