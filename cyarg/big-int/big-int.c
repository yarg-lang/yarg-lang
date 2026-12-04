//
//  big-int.c
//  BigInt
//
//  Created by dlm on 18/01/2026.
//

#include "big-int.h"

#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <assert.h> // should cause runtime error in target

union TwoDigits
{
    struct
    {
        uint16_t l16_;
        uint16_t h16_;
    };
    int32_t i32_;
    uint32_t u32_;
};
typedef union TwoDigits TwoDigits;

union FourDigits
{
    struct
    {
        uint16_t a16_;
        uint16_t b_[3];
    };
    struct
    {
        uint32_t l32_;
        uint32_t h32_;
    };
    int64_t ll64_;
    uint64_t ull64_;
};
typedef union FourDigits FourDigits;

/*
 a +  b
 a + -b        => a - b
 -a +  b        => b - a
 -a + -b        => -(a + b)

 a -  b
 a - -b        => a + b
 -a -  b        => -(a + b)
 -a - -b        => b - a

 A - a
 a - A        => -(A - a)
 */

static void addPos(Int const *, Int const *, Int *);
static void int_sub_abs(Int const *, Int const *, Int *);
static void subAGtB(Int const *, Int const *, Int *);

void int_init(Int *i)
{
    assert(i->m_ != 0 && i->m_ % 2 == 0);
    i->neg_ = false;
    i->overflow_ = false;
    i->literal_ = false;
    i->d_ = 1;
    i->w_[0] = 0;
}

Int *int_init_concrete2(IntConcrete2 *i)
{
    i->m_ = 2;
    i->obj_ = false;
    int_init((Int *) i);
    return (Int *) i;
}

Int* int_init_concrete2_u8(IntConcrete2 *i, uint8_t to)
{
    (void) int_init_concrete2(i);
    int_set_u8(to, (Int *) i);
    return (Int *) i;
}

Int *int_init_concrete4(IntConcrete4 *i)
{
    i->m_ = 4;
    i->obj_ = false;
    int_init((Int *) i);
    return (Int *) i;
}

Int *int_init_concrete254(IntConcrete254 *i)
{
    i->m_ = 254;
    i->obj_ = false;
    int_init((Int *) i);
    return (Int *) i;
}


void int_set_i(int64_t to, Int *i)
{
    assert(i->m_ != 0 && i->m_ % 2 == 0);
    i->overflow_ = false;

    uint64_t v;
    if (to < 0)
    {
        if (to == INT64_MIN)
        {
            v = 9223372036854775808ull;
        }
        else
        {
            v = (uint64_t) -to;
        }
    }
    else
    {
        v = (uint64_t) to;
    }
    int_set_u(v, i);
    i->neg_ = to < 0;
}

void int_set_u8(uint8_t to, Int *i)
{
    assert(i->m_ != 0 && i->m_ % 2 == 0);
    i->overflow_ = false;
    i->neg_ = false;

    i->w_[0] = (uint32_t) to;
    i->d_ = 1;
}

void int_set_u(uint64_t to, Int *i)
{
    assert(i->m_ != 0 && i->m_ % 2 == 0);
    i->overflow_ = false;
    i->neg_ = false;

    uint32_t *ip = i->w_;
    for (; ip < &i->w_[i->m_ / 2] && to > 0;)
    {
        *ip++ = (uint32_t) to;
        to /= 4294967296u;
    }
    if (to > 0)
    {
        i->overflow_ = true;
    }
    i->d_ = (uint8_t)((ip - i->w_) * 2);
    if (i->d_ == 0)
    {
        i->w_[0] = 0u;
        i->d_ = 1;
    }
    else
    {
        uint16_t const *const h = (uint16_t *) i->w_;
        if (h[i->d_ - 1] == 0u) // overshot
        {
            i->d_--;
        }
    }
}

static IntConcrete2 const ten = {.m_ = 2, .d_ = 1, .w_[0] = 10};

void int_set_s(char const *s, Int *i)
{
    int_init(i);
    IntConcrete2 digit;
    int_init_concrete2(&digit);
    IntConcrete254 acc;
    int_init_concrete254(&acc);

    bool neg;
    if (*s == '-')
    {
        s++;
        neg = true;
    }
    else
    {
        neg = false;
    }
    while (*s != 0)
    {
        int_mul((Int *) &ten, i, (Int *) &acc); // todo mul by uint16 optimisation
        int d = *s++ - '0';
        int_set_i(d, (Int *) &digit); // todo add to uint16 optimisation
        int_add((Int *) &acc, (Int *) &digit, i);
    }
    i->neg_ = neg;
}

void int_set_t(Int const *v, Int *i)
{
    assert(i->m_ != 0 && i->m_ % 2 == 0 && i->m_ >= v->d_);
    i->neg_ = v->neg_;
    i->overflow_ = v->overflow_;
    i->d_ = v->d_;
    assert(i->m_ >= v->d_);
    memcpy(i->w_, v->w_, (v->d_ + 1) / 2 * sizeof v->w_[0]);
}

void int_add(Int const *a, Int const *b, Int *r)
{
    if (a->neg_)
    {
        if (b->neg_)
        {
            addPos(a, b, r);
            r->neg_ = true;
        }
        else
        {
            int_sub_abs(b, a, r);
        }
    }
    else
    {
        if (b->neg_)
        {
            int_sub_abs(a, b, r);
        }
        else
        {
            addPos(a, b, r);
            r->neg_ = false;
        }
    }
}

void addPos(Int const *a, Int const *b, Int *r)
{
    uint16_t carry = 0;
    uint16_t *rp = (uint16_t *) r->w_;
    uint16_t *const re = &rp[r->m_];
    uint16_t const *ap = (uint16_t const *) a->w_;
    uint16_t const *bp = (uint16_t const *) b->w_;
    uint16_t const *const ae = &ap[a->d_];
    uint16_t const *const be = &bp[b->d_];
    for (; ap < ae || bp < be; ap++, bp++)
    {
        TwoDigits ps;
        if (ap >= ae)
        {
            ps.u32_ = (uint32_t) *bp + (uint32_t) carry;
        }
        else if (bp >= be)
        {
            ps.u32_ = (uint32_t) *ap + (uint32_t) carry;
        }
        else
        {
            ps.u32_ = (uint32_t) *ap + (uint32_t) *bp + (uint32_t) carry;
        }
        if (rp < re)
        {
            *rp++ = ps.l16_;
            carry = ps.h16_;
        }
        else
        {
            if (ps.u32_ != 0)
            {
                r->overflow_ = true;
                return;
            }
        }
    }
    if (rp < re)
    {
        *rp = carry; // only needs to be done (if carry is zero) of odd number of digits but saves a test
        if (carry > 0)
        {
            rp++;
            if (rp < re) // only needs to be done of odd number of digits but saves a test
            {
                *rp = 0;
            }
        }
    }
    else
    {
        if (carry > 0)
        {
            r->overflow_ = true;
        }
    }
    r->d_ = (uint8_t)(rp - (uint16_t *) r->w_);
}

void int_sub(Int const *a, Int const *b, Int *r)
{
    if (a->neg_)
    {
        if (b->neg_)
        {
            int_sub_abs(b, a, r);
        }
        else
        {
            addPos(a, b, r);
            r->neg_ = true;
        }
    }
    else
    {
        if (b->neg_)
        {
            addPos(a, b, r);
            r->neg_ = false;
        }
        else
        {
            int_sub_abs(a, b, r);
        }
    }
}

void int_shift(int shift, Int *i)
{
    uint16_t *const h = (uint16_t *) i->w_;
    if (i->d_ != 1 || h[0] != 0u)
    {
        if (shift >= 0)
        {
            if (i->d_ + shift > i->m_)
            {
                i->overflow_ = true;
                return;
            }

            memmove(&h[shift], &h[0], i->d_ * sizeof h[0]);
            memset(&h[0], 0, shift * sizeof h[0]);
            i->d_ += shift;
            if (i->d_ < i->m_)
            {
                h[i->d_] = 0u; // only need to do if rd.d_ + shift && shift is odd - but why not
            }
        }
        else
        {
            assert(i->d_ + shift >= 0);

            memmove(&h[0], &h[-shift], ((int)i->d_ + shift) * sizeof h[0]);
            memset(&h[i->d_ + shift], 0, -shift *  sizeof h[0]);
            i->d_ += shift;
            if (i->d_ == 0)
            {
                i->d_ = 1;
                assert(h[0] == 0u);
            }
        }
    }
}

void int_sub_abs(Int const *a, Int const *b, Int *r)
{
    IntComp comp = int_is_abs(a, b);
    if (comp == INT_LT)
    {
        subAGtB(b, a, r);
        r->neg_ = true;
    }
    else
    {
        subAGtB(a, b, r);
        r->neg_ = false;
    }
}

static void subAGtB(Int const *a, Int const *b, Int *r)
{
    uint16_t borrow = 0;
    uint16_t *rp = (uint16_t *) r->w_;
    uint16_t *const re = &rp[r->m_];
    uint16_t const *ap = (uint16_t const *) a->w_;
    uint16_t const *const ae = &ap[a->d_];
    uint16_t const *bp = (uint16_t const *) b->w_;
    uint16_t const *const be = &bp[b->d_];
    for (; ap < ae; ap++, bp++)
    {
        uint16_t ad = *ap, bd;
        if (bp < be)
        {
            bd = *bp;
        }
        else
        {
            bd = 0u;
        }
        TwoDigits pd;
        pd.u32_ = (uint32_t) bd + (uint32_t) borrow;
        if (pd.u32_ > ad)
        {
            borrow = 1;
            pd.u32_ = 0x10000u + (uint32_t) ad - pd.u32_;
            assert(pd.h16_ == 0u);
        }
        else
        {
            borrow = 0;
            pd.u32_ = (uint32_t) ad - pd.u32_;
            assert(pd.h16_ == 0u);
        }
        if (rp < re)
        {
            *rp++ = pd.l16_;
        }
        else
        {
            if (pd.l16_ != 0u)
            {
                r->overflow_ = true;
                return;
            }
        }
    }
    uint16_t *const rh = (uint16_t *) r->w_;
    r->d_ = (uint8_t)(rp - rh);
    if (r->d_ % 2 == 1)
    {
        rh[r->d_] = 0; // todo optimize - don’t need to do this if the following is true
    }
    while (r->d_ > 1 && rh[r->d_ - 1] == 0)
    {
        r->d_--;
    }
}

void int_mul(Int const *a, Int const *b, Int *r)
{
    IntConcrete254 pp;
    int_init_concrete254(&pp);

    int_set_i(0, r);
    uint16_t *const rh = (uint16_t *) r->w_;
    uint16_t const *const ah = (uint16_t const *) a->w_;
    uint16_t const *const bh = (uint16_t const *) b->w_;

    uint16_t *rpn = rh;
    for (uint16_t const *ap = ah; ap < &ah[a->d_]; ap++)
    {
        uint16_t *rp = rpn;
        rpn = rp + 1;
//        printf("%ld->%ld", ap - a->h_, rp - r->h_);
        for (uint16_t const *bp = bh; bp < &bh[b->d_]; bp++, rp++)
        {
//            printf(".%ld/%ld", ap - a->h_, bp - b->h_);
            int_set_i((uint32_t) *ap * (uint32_t) *bp, (Int *) &pp); // todo cast to int32 to use M0 single instruction mul
            if (rp - rh + pp.d_ > r->m_)
            {
                r->overflow_ = true;
                break;
            }
            int_shift((int)(rp - rh), (Int *) &pp);
//            printf("%d:%d := %d %d\n", (int)pp.h16_, (int)pp.l16_, (int)*ap, (int)*bp);
            int_add(r, (Int *) &pp, r); // todo add shifted uint32 optimisation
            if (r->overflow_)
            {
                break;
            }
        }
    }
    r->neg_ = a->neg_ ^ b->neg_;
}

/*
        _____1774
 473046)839264859 => /5 as first attempt
         473046 D*16
        7568736 N-
        -------
         82391259 RN>D
         473046 D*1
         473046 RN-
         ------
         35086659 RN<D Shift
          473046 SD*7
         3311322 RN-
         -------
          1973439 RN<SD Shift
           473046 SD*3
          1419138
          -------
          0554301 RN>D
           473046 *1
          =======
            81255 RN<SD && D==SD Terminate
 */
void int_div(Int const *n, Int const *d, Int *q, Int *r)
{
    bool nSign = n->neg_;
    bool dSign = d->neg_;

    if (int_is_abs(n, d) == INT_LT)
    {
        if (r != 0)
        {
            if (!int_is_zero(n) && ((nSign && !dSign) || (!nSign && dSign)))
            {
                // adjust for yarg’s weird %
                int_add(n, d, r);
            }
            else
            {
                int_set_t(n, r);
            }
        }
        int_init(q);
        return;
    }

    if (r != 0 && r->m_ < d->d_)
    {
        r->overflow_ = true;
        return;
    }

    IntConcrete254 qDigit;
    int_init_concrete254(&qDigit);
    IntConcrete254 reduceBy;
    int_init_concrete254(&reduceBy);
    IntConcrete254 reducingNumerator;
    int_init_concrete254(&reducingNumerator);
    IntConcrete254 shiftingDenominator;
    int_init_concrete254(&shiftingDenominator);

    uint16_t const *const dh = (uint16_t const *) d->w_;
    uint32_t testDenominator = dh[d->d_ - 1];
    assert(testDenominator != 0);
    testDenominator++;

    // Shift denominator to be one digit to the right of the numerator
    // if n and d are the same length, assume numerator is one longer. Increase wirh a leading zero.
    int_set_t(n, (Int *) &reducingNumerator);
    reducingNumerator.neg_ = false;
    int nDigit = reducingNumerator.d_ - 1;

    int_set_t(d, (Int *) &shiftingDenominator);
    shiftingDenominator.neg_ = false;
    int shift = reducingNumerator.d_ - shiftingDenominator.d_ - 1;
    if (shift == -1)
    {
        shift = 0;
        nDigit++;
    }
    else if (shift >= 1)
    {
        int_shift(shift, (Int *) &shiftingDenominator);
    }
    else
    {
        assert(shift == 0);
    }
    int_init(q);

    while (1)
    {
        if (int_is_abs((Int *) &reducingNumerator, (Int *) &shiftingDenominator) == INT_LT) // should never be true on first iteration
        {
            if (shift == 0)
            {
                break;
            }
            else
            {
                shift--;
                nDigit--;
                //shifts++;
                int_shift(-1, (Int *) &shiftingDenominator);
                int_shift(1, q);
                if (q->overflow_)
                {
                    return;
                }
            }
        }

        uint16_t const *const rnh = (uint16_t const *) reducingNumerator.w_;
        TwoDigits guessNumerator;
        if (nDigit < 1)
        {
            assert(nDigit == 0);
            guessNumerator.u32_ = rnh[0];
        }
        else
        {
            if (nDigit >= reducingNumerator.d_) // todo - combine with the preceding test
            {
                guessNumerator.h16_ = 0u;
            }
            else
            {
                guessNumerator.h16_ = rnh[nDigit];
            }
            guessNumerator.l16_ = rnh[nDigit - 1];
        }
        uint32_t guessMultiplier = guessNumerator.u32_ / testDenominator; // todo compare div_u32u32();
        if (guessMultiplier == 0u)
        {
            guessMultiplier = 1u;
        }

        int_set_i(guessMultiplier, (Int *) &qDigit);
        int_mul((Int *) &shiftingDenominator, (Int *) &qDigit, (Int *) &reduceBy);

        if (int_is_abs((Int *) &reducingNumerator, (Int *) &reduceBy) != INT_LT)
        {
            subAGtB((Int *) &reducingNumerator, (Int *) &reduceBy, (Int *) &reducingNumerator);
            addPos((Int *) &qDigit, q, q);
        }
        else // Guessed too high
            ;
    }
    q->neg_ = nSign ^ dSign;
    if (r != 0)
    {
        int_set_t((Int *) &reducingNumerator, r);
        r->neg_ = nSign;
        // adjust for yarg’s weird %
        if (!int_is_zero(n) && ((nSign && !dSign) || (!nSign && dSign)))
        {
            int_add(r, d, r);
        }
    }
}

void int_neg(Int *i)
{
    i->neg_ = !i->neg_;
}

bool int_is_zero(Int const *i)
{
    uint16_t const *const ih = (uint16_t const *) i->w_;
    return ih[0] == 0 && i->d_ == 1;
}

IntComp int_is(Int const *a, Int const *b)
{
    IntComp r;
    if (a == b)
    {
        r = INT_EQ;
    }
    else
    {
        uint16_t const *const ah = (uint16_t const *) a->w_;
        uint16_t const *const bh = (uint16_t const *) b->w_;
        if (a->neg_ != b->neg_)
        {
            if (a->d_ == 1 && b->d_ == 1 && ah[0] == 0 && bh[0]  == 0) // check for zero and -ve zero
            {
                r = INT_EQ;
            }
            else
            {
                r = a->neg_ ? INT_LT : INT_GT;
            }
        }
        else // same sign
        {
            r = int_is_abs(a, b);
            if (a->neg_)
            {
                if (r == INT_LT)
                {
                    r = INT_GT;
                }
                else if (r == INT_GT)
                {
                    r = INT_LT;
                }
            }
        }
    }
    return r;
}

IntComp int_is_abs(Int const *a, Int const *b)
{
    if (a->d_ == b->d_) // same length
    {
        int last = (a->d_ + 1) / 2 - 1;
        uint32_t const *ap = &a->w_[last];
        for (uint32_t const *bp = &b->w_[last]; bp >= &b->w_[0]; ap--, bp--)
        {
            uint32_t ad = *ap, bd = *bp;
            if (ad > bd)
            {
                return INT_GT;
            }
            else if (ad < bd)
            {
                return INT_LT;
            }
        }
        return INT_EQ;
    }
    else if (a->d_ > b->d_)
    {
        return INT_GT;
    }
    else // (a->d_ < b->d_)
    {
        return INT_LT;
    }
}

IntRange int_is_range(Int const *i, int64_t l, uint64_t u)
{
    IntRange r;
    IntConcrete254 t;

    int_init_concrete254(&t);

    int_set_u(u, (Int *) &t);
    if (int_is(i, (Int *) &t) == INT_GT)
    {
        r = INT_ABOVE;
    }
    else
    {
        int_set_i(l, (Int *) &t);
        if (int_is(i, (Int *) &t) == INT_LT)
        {
            r = INT_BELOW;
        }
        else
        {
            r = INT_WITHIN;
        }
    }

    return r;
}

static const IntConcrete2 tenToTheFour = {.m_ = 2, .d_ = 1, .w_[0] = 10000u};
static const IntConcrete4 tenToTheNineteen = {.m_ = 4, .d_ = 4, .w_ = {2313682944u, 2328306436u}}; // 10000000000000000000

char const *int_to_s(Int const *i, char *s, int n)
{
    char *out = &s[n - 1];
    *out = '\0';

    IntConcrete254 v;
    int_init_concrete254(&v);

    int_set_t(i, (Int *) &v);
    v.neg_ = false;

    static IntConcrete4 r;
    int_init_concrete4(&r);

    while (!int_is_zero((Int *) &v))
    {
        int_div((Int *) &v, (Int *) &tenToTheNineteen, (Int *) &v, (Int *) &r);

        FourDigits rem = {.l32_ = r.w_[0], .h32_ = r.d_ > 2 ? r.w_[1] : 0u};
        bool leading = int_is_zero((Int *) &v);
        for (int c = 0; c < 19 && out > s; c++)
        {
            char ch = (char) (rem.ull64_ % 10u + '0');
            if (!leading || rem.ull64_ != 0)
            {
                *--out = ch;
            }
            rem.ull64_ /= 10u;
        }
    }
    if (out == &s[n - 1]) // todo optimise - break to for loop above if rem and v are zero
    {
        *--out = '0';
    }
    else if (i->neg_)
    {
        *--out = '-';
    }

    return out;
}

int64_t int_to_i64(Int const *i)
{
    FourDigits r;
    r.l32_ = i->w_[0];
    if  (i->d_ <= 2)
    {
        r.h32_ = 0;
    }
    else
    {
        r.h32_ =  i->w_[1];
    }
    if (i->neg_)
    {
        if (r.ull64_ >= 0x8000000000000000u)
        {
            r.ll64_ = INT64_MIN;
        }
        else
        {
            r.ll64_ = -r.ll64_;
        }
    }
    else
    {
        r.ull64_ &= 0x7FFFFFFFFFFFFFFFu;
    }
    return r.ll64_;
}

uint64_t int_to_u64(Int const *i)
{
    FourDigits r;
    r.l32_ = i->w_[0];
    if  (i->d_ <= 2)
    {
        r.h32_ = 0;
    }
    else
    {
        r.h32_ =  i->w_[1];
    }
    if (i->neg_)
    {
        r.ull64_ = 0;
    }
    return r.ull64_;
}

int32_t int_to_i32(Int const *i)
{
    TwoDigits r;
    r.u32_ = i->w_[0];
    if (i->neg_)
    {
        if (r.u32_ > 0x80000000u)
        {
            r.u32_ = -0x80000000u;
        }
        r.i32_ = -r.i32_;
    }
    else
    {
        if (r.u32_ > 0x7FFFFFFFu)
        {
            r.u32_ = 0x7FFFFFFFu;
        }
    }
    return r.i32_;
}

uint32_t int_to_u32(Int const *i)
{
    uint32_t r = i->w_[0];
    return r;
}

void int_invariant(Int const *i)
{
    assert((int) i->neg_ == 1 || (int)i->neg_ == 0);
    assert(!i->overflow_);
    assert(i->m_ % 2 == 0);
    assert(i->d_ >= 1 && i->d_ <= i->m_);
    // check top half-word is zero if length is odd
    uint16_t const *const ih = (uint16_t const *) i->w_;
    if (i->d_ % 2 == 1)
    {
        assert(ih[i->d_] == 0);
    }
    // check no leading zeros
    if (i->d_ > 1)
    {
        assert(ih[i->d_ - 1] != 0);
    }
}

static const int randMaxDigits = 254;

void int_make_random(Int *i)
{
    i->overflow_ = false;
    i->neg_ = rand() > RAND_MAX / 2;
    i->d_ = 1 + rand() / (RAND_MAX / randMaxDigits);
    i->m_ = i->d_ + i->d_ % 2;
    assert(i->d_ <= randMaxDigits);
    uint16_t *const ih = (uint16_t *) i->w_;
    for (int x = 0; x < i->d_; x++)
    {
        ih[x] = (uint16_t) rand();
    }
    while (ih[i->d_ - 1] == 0)
    {
        ih[i->d_ - 1] = (uint16_t) rand();
    }
    if (i->d_ < i->m_)
    {
        ih[i->d_] = 0u;
    }
}

void int_print(Int const *i)
{
    char s[INT_STRLEN_FOR_INT254];
    const char *out = int_to_s(i, s, INT_STRLEN_FOR_INT254);
    printf("%s", out);
}

void int_for_bc(Int const *a)
{
    int i = 0;
    if (a->neg_)
    {
        printf("(-");
    }
    uint16_t const *const ah = (uint16_t const *) a->w_;
    for (; i < a->d_ - 1; i++)
    {
        printf("(%d+65536*", ah[i]);
    }
    printf("%d", ah[i]);
    for (i = 0; i < a->d_ - 1; i++)
    {
        printf(")");
    }
    if (a->neg_)
    {
        printf(")");
    }
}
