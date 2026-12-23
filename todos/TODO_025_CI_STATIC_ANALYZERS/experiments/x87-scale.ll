target triple = "x86_64-unknown-linux-gnu"

define x86_fp80 @scale(i8 %level) {
entry:
  %shift = and i8 %level, 63
  %wide = zext i8 %shift to i64
  %power = shl nuw i64 1, %wide
  %as_fp = uitofp i64 %power to x86_fp80
  %value = fmul x86_fp80 %as_fp, 0xK3FFEE666666666666666
  ret x86_fp80 %value
}
