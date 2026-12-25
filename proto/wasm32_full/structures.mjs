import {fn,proc} from './emit.mjs';

// Degree-eight B-tree. Nodes are 128 bytes; the count and slot cursors are
// byte offsets, so a full node has 60 bytes of keys. Children are pointers.
export const btree_ops = {
  alloc:fn('','q','128 L :q 128 q 128 + S q 0 128 fill q'),
  slot:fn('p key','i',`
    block loop i p L >= brif:1 p i + L:4 key >= brif:1 i 4 + :i br:0 end end i`),
  split:proc('p i','t a b len',`
    p i + :t t L:64 :a @alloc :b a 28 S b 28 S
    b 4 + a 36 + 28 copy b 64 + a 96 + 32 copy
    p L i - :len t 8 + t 4 + len copy t 72 + t 68 + len copy
    t a L:32 S:4 t b S:68 p p L 4 + S`),
  insert:fn('root key','p i t',`
    root L 60 == if @alloc :p p root S:64 p :root p 0 @split end
    root :p block loop p L:64 ! brif:1 p key @slot :i p i + :t
      t L:64 L 60 == if p i @split t t L:4 key < 2 << + :t end
      t L:64 :p br:0 end end
    p key @slot :i p i + :t t 8 + t 4 + p L i - copy t key S:4 p p L 4 + S root`),
  lookup:fn('p key','i t',`
    loop p key @slot :i p i + :t i p L < if t L:4 key == if t L:4 ret end end
      t L:64 :p p brif:0 end 0`),
  repair:proc('p i','t a b x y len',`
    i i p L == 2 << - :i p i + :t t L:64 :a t L:68 :b a L :x b L :y
    x 28 > if
      b 8 + b 4 + y copy b 68 + b 64 + y 4 + copy
      b a x + L:64 S:64 b t L:4 S:4 t a x + L S:4 a x 4 - S b y 4 + S ret
    end
    a x + t L:4 S:4
    y 28 > if
      a x + b L:64 S:68 t b L:4 S:4
      b 4 + b 8 + y 4 - copy b 64 + b 68 + y copy a x 4 + S b y 4 - S ret
    end
    a x + 8 + b 4 + y copy a x + 68 + b 64 + y 4 + copy a x y + 4 + S
    p L i - 4 - :len t 4 + t 8 + len copy t 68 + t 72 + len copy p p L 4 - S`),
  erase:proc('p key','i t hit child pred',`
    p key @slot :i p i + :t i p L < t L:4 key == & :hit
    p L:64 ! if hit ! if trap end t 4 + t 8 + p L i - 4 - copy p p L 4 - S ret end
    t L:64 :child hit if
      child :pred block loop pred L:64 ! brif:1 pred pred L + L:64 :pred br:0 end end
      pred pred L + L :key t key S:4
    end
    child key @erase child L 28 < if p i @repair end`),
  run:fn('p n out','root q i len',`
    n 2 << :len 128 out len + S @alloc :root
    0 :i loop root p i + L @insert :root i 4 + :i i len < brif:0 end
    p len + :p 0 :i loop out i + root p i + L @lookup S i 4 + :i i len < brif:0 end
    p len + :p 0 :i loop root p i + L @erase root L ! if root L:64 :root end
      i 4 + :i i len < brif:0 end root`)
};

// SAT arena: trail length at 128; values, bias, trail, heads, next follow.
// Occurrence lists and sign order match the canonical solver exactly.
export const sat_tiny = {
  assign:proc('lit','n',`
    128 L :n n 2 << lit S:1856 128 n 1 + S lit 1 >> 2 << lit 1 & S:256`),
  propagate:fn('f cursor','k p a b x y',`
    block loop cursor 128 L >= brif:1
      cursor 2 << L:1856 1 ^ 2 << L:2656 :k cursor 1 + :cursor
      block loop k 0 <s brif:1 f k 3 / 12 * + :p
        p k 1 + 3 % 2 << + L :a p k 2 + 3 % 2 << + L :b
        a 1 >> 2 << L:256 :x b 1 >> 2 << L:256 :y
        x a 1 & != y b 1 & != & if
          x 0 >=s y 0 >=s & if 0 ret end
          x 0 >=s y 0 >=s | if a b x 0 <s select @assign end
        end
        k 2 << L:4256 :k br:0
      end end br:0
    end end 1`),
  search:fn('f var','saved sign n',`
    block loop var 200 >= if 1 ret end var 2 << L:256 0 <s brif:1 var 1 + :var br:0 end end
    128 L :saved loop
      var 1 << sign var 2 << L:1056 0 >s ^ + @assign
      f saved @propagate if f var 1 + @search if 1 ret end end
      128 L :n block loop n saved <= brif:1 n 1 - :n n 2 << L:1856 1 >> 2 << -1 S:256 br:0 end end
      128 saved S sign 1 + :sign sign 2 < brif:0
    end 0`),
  solve:fn('f','k lit i j',`
    128 0 S 256 255 800 fill 1056 0 800 fill 2656 255 1600 fill
    loop f k 2 << + L :lit lit 1 >> 2 << :i lit 2 << :j
      i i L:1056 1 -1 lit 1 & select + S:1056
      k 2 << j L:2656 S:4256 j k S:2656 k 1 + :k k 2250 < brif:0 end
    f 0 @search`),
  run:fn('p n out','',`
    loop out p @solve S out 4 + 256 800 copy out 804 + :out p 9000 + :p n 1 - :n n brif:0 end 0`)
};
