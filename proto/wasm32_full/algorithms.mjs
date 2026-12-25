import {readFileSync} from 'node:fs';
import {fn,proc} from './emit.mjs';
import {btree_ops,sat_tiny} from './structures.mjs';

// The common ABI is run(input, count, output). Caller-owned memory, no imports.
const quicksort = {
  run:fn('p n out','', 'p p n 3 << + @sort 0'),
  sort:proc('p z','i j m a/q b/q c/q t/q v/q',`
    block loop z p - 160 <= brif:1
      p Q :a  p z p - 4 >> 3 << + Q :b  z 8 - Q :c
      a b q> if a :t b :a t :b end
      a b c c b q> select c a q< select :v
      p :i z :j
      block loop
        block loop i Q v q< ! brif:1 i 8 + :i br:0 end end
        block loop j 8 - Q v q> ! brif:1 j 8 - :j br:0 end end
        i j 8 - >= brif:1
        j 8 - :j i Q :t i j Q SQ j t SQ i 8 + :i br:0
      end end
      i p - z i - < if p i @sort i :p else i z @sort i :z end br:0
    end end
    p 8 + :i block loop i z >= brif:1 i Q :v i :j
      block loop j p == brif:1 j 8 - Q :t t v q> ! brif:1
        j t SQ j 8 - :j br:0 end end
      j v SQ i 8 + :i br:0
    end end`)
};
const hashSource = readFileSync(new URL('../../bench/ref_c/sha256.c',import.meta.url),'utf8');
const constants = key => hashSource.split(key)[1].split('};')[0].match(/0x[\da-f]+/gi).map(Number);
const table = [...constants('k[64] = {'),...constants('initial[] = {')];
const words = [...'abcdefgh'];
const sha256 = {
  table,
  swap:fn('x','', 'x 8 ror 0xff00ff00 & x 24 ror 0x00ff00ff & |'),
  run:fn('p n out','limit i x y a b c d e f g h t u',`
    p n 72 + -64 & + :limit
    p n + 128 SB p n + 1 + :i i 0 limit i - fill
    limit 8 - n 29 >> @swap S limit 4 - n 3 << @swap S
    out table 256 + 32 copy
    loop
      0 :i loop i p i + L @swap S:512 i 4 + :i i 64 < brif:0 end
      loop i L:452 :x i L:504 :y
        i i L:448 i L:484 + x 7 ror x 18 ror ^ x 3 >> ^ +
        y 17 ror y 19 ror ^ y 10 >> ^ + S:512
        i 4 + :i i 256 < brif:0 end
      ${words.map((w,k) => 'out L:' + k*4 + ' :' + w).join(' ')}
      0 :i loop
        h e 6 ror e 11 ror ^ e 25 ror ^ + g e f g ^ & ^ + table i + L + i L:512 + :t
        a 2 ror a 13 ror ^ a 22 ror ^ a b & a b ^ c & | + :u
        g :h f :g e :f d t + :e c :d b :c a :b t u + :a
        i 4 + :i i 256 < brif:0 end
      ${words.map((w,k) => 'out out L:' + k*4 + ' '+ w + ' + S:' + k*4).join(' ')}
      p 64 + :p p limit < brif:0
    end
    0 :i loop out i + :x x x L @swap S i 4 + :i i 32 < brif:0 end 0`)
};
// Two nibble tables: each high/low intersection selects one class bit.
// Duplicate classes use bits 4..6 and fold into bits 0..2 after the lookup.
function nibbleTables() {
  const masks = new Uint8Array(32);
  const sets = ['\t\n\v\f\r','()',',','"',' ','[]{}',':;'];
  sets.forEach((set,k) => {
    for (const c of set) {
      const x = c.charCodeAt(0);
      masks[x & 15] |= 1 << k; masks[16 + (x >> 4)] |= 1 << k;
    }
  });
  return [...new Uint32Array(masks.buffer)];
}
const byte_scan = {
  table:nibbleTables(),
  run:fn('p n out','limit v/v lo/v hi/v',`
    table V :lo table V:16 :hi p n + :limit loop p V :v
      lo v 15 splat vand swizzle hi v 4 vshr swizzle vand :v
      out v 15 splat vand v 4 vshr vor SV
      p 16 + :p out 16 + :out p limit < brif:0 end 0`)
};
// The 32 f32 sums live immediately below p. Walk this circular buffer in
// SIMD-width steps, accumulating across chunks and reducing left to right.
const simd_dot = {
  run:fn('p n q','limit sums i a result/f',`
    p 128 - :sums p n 2 << + :limit
    loop sums i + :a a a V p V q V vmul vadd SV
      i 16 + 127 & :i p 16 + :p q 16 + :q p limit < brif:0 end
    sums 128 + :limit loop result sums F f+ :result sums 4 + :sums sums limit < brif:0 end
    result bits`)
};
const sexpr_parse = {
  run:fn('p n out','limit base link opened used node ch',`
    p :base p n + :limit out 8 + :link
    block loop p limit >= brif:1 p B :ch p 1 + :p
      ch 59 == if
        block loop p limit >= brif:1 p B 10 == brif:1 p 1 + :p br:0 end end br:1 end
      ch 32 <= brif:0
      ch 41 == if
        opened ! if trap end opened :node node L:12 :opened node 0 S:12
      else
        used 1 + :used link used S out used 4 << + :node
        node p base - 1 - S node 0 S:8 node 0 S:12
        ch 40 == if node opened S:12 node :opened node 8 + :link br:2 end
        ch 34 == if
          block loop p limit >= if trap end p B :ch p 1 + :p ch 34 == brif:1
            p ch 92 == + :p br:0 end end
        else
          block loop p limit >= brif:1 p B :ch ch 32 <= ch 40 - 1 <= | ch 59 == | ch 34 == | brif:1
            p 1 + :p br:0 end end
        end
      end
      node p base - S:4 node 12 + :link br:0
    end end opened if trap end used`)
};
const mini_compile = {
  reg:fn('x','', 'x 48 - :x x 8 >= if trap end x x 3 >= 3 * +'),
  run:fn('p n out','q op a b val ch',`
    out :q loop p B :op
      op 114 == if q 195 SB q 1 + :q p 4 + :p
      else
        p B:5 @reg :a p 7 + :p
        op 109 == p 6 - B 111 == & if
          0 :val block loop p B 48 - :ch ch 9 > brif:1 val 10 * ch + :val p 1 + :p br:0 end end
          a 8 >= if q 65 SB q 1 + :q end
          q 184 a 7 & | SB q val S:1 q 5 + :q
        else
          p B:1 @reg :b p 2 + :p q 72 a 3 >> 2 << | b 3 >> | SB q 1 + :q
          op 109 == if q 15 SB q 1 + :q q 175 SB
          else q 3 43 51 op 115 == select op 97 == select SB end
          q 192 a 7 & 3 << | b 7 & | SB:1 q 2 + :q
        end
        p B 10 != if trap end p 1 + :p
      end n 1 - :n n brif:0 end q out -`)
};
export const programs = {quicksort, sha256, byte_scan, sexpr_parse, btree_ops, simd_dot, sat_tiny, mini_compile};
