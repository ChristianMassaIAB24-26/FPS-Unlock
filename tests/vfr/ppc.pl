#!/usr/bin/env perl
# Interprete minimo de PowerPC (32 bits, enteros y coma flotante) para ejecutar las pruebas sin
# consola ni emulador. Carga un ELF estatico; escribir en 0xF0000000 imprime un caracter y la
# instruccion trap termina. Una instruccion que no conozca detiene la prueba con un error.
use strict;
use warnings;

my $M = 0xFFFFFFFF;
my (%page, @r, @f, @cr, $lr, $ctr, $ca, $out);
@r = (0) x 32; @f = (0.0) x 32; @cr = (0) x 32; ($lr, $ctr, $ca, $out) = (0, 0, 0, '');

sub rd8 { my $a = $_[0] & $M; my $p = $page{$a >> 12}; die sprintf("lectura fuera de memoria %08X\n", $a) unless $p; vec($$p, $a & 0xFFF, 8) }
sub wr8 {
    my ($a, $v) = ($_[0] & $M, $_[1]);
    if ($a >= 0xF0000000) { $out .= chr($v & 255); return }
    my $p = $page{$a >> 12}; die sprintf("escritura fuera de memoria %08X\n", $a) unless $p;
    vec($$p, $a & 0xFFF, 8) = $v & 255;
}
sub rd { my ($a, $n) = @_; my $v = 0; $v = ($v << 8) | rd8($a + $_) for 0 .. $n - 1; $v }
sub wr { my ($a, $n, $v) = @_; wr8($a + $_, $v >> (8 * ($n - 1 - $_))) for 0 .. $n - 1 }
sub s16 { my $v = $_[0] & 0xFFFF; $v & 0x8000 ? $v - 0x10000 : $v }
sub s32 { my $v = $_[0] & $M; $v & 0x80000000 ? $v - 4294967296 : $v }
sub single { unpack 'f>', pack 'f>', $_[0] }
sub setcr { my ($n, $a, $b) = @_; @cr[4 * $n .. 4 * $n + 3] = ($a < $b ? 1 : 0, $a > $b ? 1 : 0, $a == $b ? 1 : 0, 0) }
sub mask { my ($b, $e) = @_; my $x = $M >> $b; my $y = ($M << (31 - $e)) & $M; $b <= $e ? $x & $y : $x | $y }
sub rotl { my ($v, $n) = @_; $n ? (($v << $n) | ($v >> (32 - $n))) & $M : $v }

open my $fh, '<:raw', $ARGV[0] or die "$ARGV[0]: $!\n";
my $elf = do { local $/; <$fh> };
die "no es un ELF de PowerPC\n" unless substr($elf, 0, 6) eq "\x7FELF\x01\x02" && unpack('n', substr $elf, 18, 2) == 20;
my ($entry, $phoff) = unpack 'NN', substr $elf, 24, 8;
my ($phsize, $phnum) = unpack 'nn', substr $elf, 42, 4;
sub map_range { my ($a, $n) = @_; for ($a >> 12 .. ($a + $n) >> 12) { $page{$_} //= do { my $s = "\0" x 4096; \$s } } }
for my $i (0 .. $phnum - 1) {
    my ($type, $off, $va, undef, $fsz, $msz) = unpack 'N6', substr $elf, $phoff + $i * $phsize, 24;
    next unless $type == 1 && $msz;
    map_range($va, $msz);
    wr8($va + $_, ord substr $elf, $off + $_, 1) for 0 .. $fsz - 1;
}
map_range(0x7FFF0000, 0xF000);
$r[1] = 0x7FFFE000;

my $pc = $entry;
my $steps = 0;
while (1) {
    die "demasiadas instrucciones\n" if ++$steps > 50_000_000;
    my $i = unpack 'N', substr ${$page{$pc >> 12} // die sprintf("salto fuera de memoria %08X\n", $pc)}, $pc & 0xFFF, 4;
    my $next = $pc + 4;
    my $op = $i >> 26;
    my ($d, $a, $b, $c) = (($i >> 21) & 31, ($i >> 16) & 31, ($i >> 11) & 31, ($i >> 6) & 31);
    my $si = s16($i);
    my $ui = $i & 0xFFFF;
    my $rc = $i & 1;
    my $base = $a ? $r[$a] : 0;
    my $bad = sub { die sprintf("instruccion desconocida %08X en %08X\n", $i, $pc) };

    if    ($op == 14) { $r[$d] = ($base + $si) & $M }
    elsif ($op == 15) { $r[$d] = ($base + ($si << 16)) & $M }
    elsif ($op == 7)  { $r[$d] = (s32($r[$a]) * $si) & $M }
    elsif ($op == 8)  { my $t = ($r[$a] ^ $M) + ($si & $M) + 1; $ca = $t > $M ? 1 : 0; $r[$d] = $t & $M }
    elsif ($op == 12 || $op == 13) { my $t = $r[$a] + ($si & $M); $ca = $t > $M ? 1 : 0; $r[$d] = $t & $M; setcr(0, s32($r[$d]), 0) if $op == 13 }
    elsif ($op == 10) { setcr($d >> 2, $r[$a], $ui) }
    elsif ($op == 11) { setcr($d >> 2, s32($r[$a]), $si) }
    elsif ($op == 18) { my $t = $i & 0x03FFFFFC; $t -= 0x04000000 if $t & 0x02000000; $lr = $next if $rc; $next = (($i & 2) ? $t : $pc + $t) & $M }
    elsif ($op == 16 || ($op == 19 && ((($i >> 1) & 1023) == 16 || (($i >> 1) & 1023) == 528))) {
        my $x = ($i >> 1) & 1023;
        $ctr = ($ctr - 1) & $M unless $d & 4;
        my $ok = (($d & 4) || (($ctr != 0) ^ (($d >> 1) & 1))) && (($d & 16) || $cr[$a] == (($d >> 3) & 1));
        my $target = $op == 16 ? (($i & 2) ? s16($i & 0xFFFC) : $pc + s16($i & 0xFFFC)) & $M : $x == 16 ? $lr & ~3 : $ctr & ~3;
        $lr = $next if $rc;
        $next = $target if $ok;
    }
    elsif ($op == 19) {
        my $x = ($i >> 1) & 1023;
        if    ($x == 449) { $cr[$d] = $cr[$a] | $cr[$b] }
        elsif ($x == 193) { $cr[$d] = $cr[$a] ^ $cr[$b] }
        elsif ($x == 257) { $cr[$d] = $cr[$a] & $cr[$b] }
        elsif ($x == 33)  { $cr[$d] = 1 - ($cr[$a] | $cr[$b]) }
        else { $bad->() }
    }
    elsif ($op == 20) { my $m = mask($c, $i >> 1 & 31); $r[$a] = (rotl($r[$d], $b) & $m) | ($r[$a] & ~$m & $M); setcr(0, s32($r[$a]), 0) if $rc }
    elsif ($op == 21) { $r[$a] = rotl($r[$d], $b) & mask($c, $i >> 1 & 31); setcr(0, s32($r[$a]), 0) if $rc }
    elsif ($op == 24) { $r[$a] = $r[$d] | $ui }
    elsif ($op == 25) { $r[$a] = $r[$d] | ($ui << 16) }
    elsif ($op == 26) { $r[$a] = $r[$d] ^ $ui }
    elsif ($op == 27) { $r[$a] = $r[$d] ^ ($ui << 16) }
    elsif ($op == 28) { $r[$a] = $r[$d] & $ui; setcr(0, s32($r[$a]), 0) }
    elsif ($op == 29) { $r[$a] = $r[$d] & ($ui << 16); setcr(0, s32($r[$a]), 0) }
    elsif ($op == 46) { $r[$_] = rd($base + $si + 4 * ($_ - $d), 4) for $d .. 31 }
    elsif ($op == 47) { wr($base + $si + 4 * ($_ - $d), 4, $r[$_]) for $d .. 31 }
    elsif ($op >= 32 && $op <= 45) {
        my $upd = $op & 1;
        my $ea = (($upd ? $r[$a] : $base) + $si) & $M;
        my $k = $op & ~1;
        if    ($k == 32) { $r[$d] = rd($ea, 4) }
        elsif ($k == 34) { $r[$d] = rd($ea, 1) }
        elsif ($k == 36) { wr($ea, 4, $r[$d]) }
        elsif ($k == 38) { wr($ea, 1, $r[$d]) }
        elsif ($k == 40) { $r[$d] = rd($ea, 2) }
        elsif ($k == 42) { $r[$d] = s16(rd($ea, 2)) & $M }
        elsif ($k == 44) { wr($ea, 2, $r[$d]) }
        $r[$a] = $ea if $upd;
    }
    elsif ($op >= 48 && $op <= 55) {
        my $upd = $op & 1;
        my $ea = (($upd ? $r[$a] : $base) + $si) & $M;
        my $k = $op & ~1;
        if    ($k == 48) { $f[$d] = unpack 'f>', pack 'N', rd($ea, 4) }
        elsif ($k == 50) { $f[$d] = unpack 'd>', pack 'NN', rd($ea, 4), rd($ea + 4, 4) }
        elsif ($k == 52) { wr($ea, 4, unpack 'N', pack 'f>', $f[$d]) }
        elsif ($k == 54) { my @w = unpack 'NN', pack 'd>', $f[$d]; wr($ea, 4, $w[0]); wr($ea + 4, 4, $w[1]) }
        $r[$a] = $ea if $upd;
    }
    elsif ($op == 31) {
        my $x = ($i >> 1) & 1023;
        my $ea = ($base + $r[$b]) & $M;
        my $res;    # registro que se compara con 0 si la instruccion lleva punto
        if    ($x == 4)   { last if $d == 31; $bad->() }
        elsif ($x == 0)   { setcr($d >> 2, s32($r[$a]), s32($r[$b])) }
        elsif ($x == 32)  { setcr($d >> 2, $r[$a], $r[$b]) }
        elsif ($x == 266) { $res = $r[$d] = ($r[$a] + $r[$b]) & $M }
        elsif ($x == 40)  { $res = $r[$d] = ($r[$b] - $r[$a]) & $M }
        elsif ($x == 8)   { my $t = ($r[$a] ^ $M) + $r[$b] + 1; $ca = $t > $M ? 1 : 0; $res = $r[$d] = $t & $M }
        elsif ($x == 10)  { my $t = $r[$a] + $r[$b]; $ca = $t > $M ? 1 : 0; $res = $r[$d] = $t & $M }
        elsif ($x == 136) { my $t = ($r[$a] ^ $M) + $r[$b] + $ca; $ca = $t > $M ? 1 : 0; $res = $r[$d] = $t & $M }
        elsif ($x == 138) { my $t = $r[$a] + $r[$b] + $ca; $ca = $t > $M ? 1 : 0; $res = $r[$d] = $t & $M }
        elsif ($x == 202) { my $t = $r[$a] + $ca; $ca = $t > $M ? 1 : 0; $res = $r[$d] = $t & $M }
        elsif ($x == 104) { $res = $r[$d] = -$r[$a] & $M }
        elsif ($x == 235) { $res = $r[$d] = (s32($r[$a]) * s32($r[$b])) & $M }
        elsif ($x == 11)  { $res = $r[$d] = ($r[$a] * $r[$b]) >> 32 }
        elsif ($x == 459) { $res = $r[$d] = $r[$b] ? int($r[$a] / $r[$b]) : 0 }
        elsif ($x == 491) { $res = $r[$d] = $r[$b] ? int(s32($r[$a]) / s32($r[$b])) & $M : 0 }
        elsif ($x == 28)  { $res = $r[$a] = $r[$d] & $r[$b] }
        elsif ($x == 60)  { $res = $r[$a] = $r[$d] & ~$r[$b] & $M }
        elsif ($x == 444) { $res = $r[$a] = $r[$d] | $r[$b] }
        elsif ($x == 316) { $res = $r[$a] = $r[$d] ^ $r[$b] }
        elsif ($x == 124) { $res = $r[$a] = ~($r[$d] | $r[$b]) & $M }
        elsif ($x == 24)  { my $n = $r[$b] & 63; $res = $r[$a] = $n > 31 ? 0 : ($r[$d] << $n) & $M }
        elsif ($x == 536) { my $n = $r[$b] & 63; $res = $r[$a] = $n > 31 ? 0 : $r[$d] >> $n }
        elsif ($x == 824) { my $s = s32($r[$d]); $ca = $s < 0 && ($r[$d] & ((1 << $b) - 1)) ? 1 : 0; use integer; $res = $r[$a] = ($s >> $b) & 0xFFFFFFFF }
        elsif ($x == 26)  { my $n = 0; $n++ while $n < 32 && !($r[$d] >> (31 - $n) & 1); $res = $r[$a] = $n }
        elsif ($x == 922) { $res = $r[$a] = s16($r[$d]) & $M }
        elsif ($x == 954) { my $v = $r[$d] & 255; $res = $r[$a] = ($v & 128 ? $v - 256 : $v) & $M }
        elsif ($x == 23)  { $r[$d] = rd($ea, 4) }
        elsif ($x == 87)  { $r[$d] = rd($ea, 1) }
        elsif ($x == 151) { wr($ea, 4, $r[$d]) }
        elsif ($x == 215) { wr($ea, 1, $r[$d]) }
        elsif ($x == 535) { $f[$d] = unpack 'f>', pack 'N', rd($ea, 4) }
        elsif ($x == 663) { wr($ea, 4, unpack 'N', pack 'f>', $f[$d]) }
        elsif ($x == 983) { wr($ea, 4, (unpack 'NN', pack 'd>', $f[$d])[1]) }
        elsif ($x == 339) { my $s = $b << 5 | $a; $r[$d] = $s == 8 ? $lr : $s == 9 ? $ctr : $bad->() }
        elsif ($x == 467) { my $s = $b << 5 | $a; if ($s == 8) { $lr = $r[$d] } elsif ($s == 9) { $ctr = $r[$d] } else { $bad->() } }
        elsif ($x == 19)  { my $v = 0; $v = $v << 1 | $_ for @cr; $r[$d] = $v }
        else { $bad->() }
        setcr(0, s32($res), 0) if $rc && defined $res;
    }
    elsif ($op == 59 || ($op == 63 && ($i >> 1 & 31) >= 18 && ($i >> 1 & 31) != 0)) {
        my $x = $i >> 1 & 31;
        my $v = $x == 18 ? $f[$a] / $f[$b] : $x == 20 ? $f[$a] - $f[$b] : $x == 21 ? $f[$a] + $f[$b]
              : $x == 25 ? $f[$a] * $f[$c] : $x == 28 ? $f[$a] * $f[$c] - $f[$b] : $x == 29 ? $f[$a] * $f[$c] + $f[$b]
              : $x == 30 ? -($f[$a] * $f[$c] - $f[$b]) : $x == 31 ? -($f[$a] * $f[$c] + $f[$b])
              : $x == 23 ? ($f[$a] >= 0 ? $f[$c] : $f[$b]) : $bad->();
        $f[$d] = $op == 59 ? single($v) : $v;
    }
    elsif ($op == 63) {
        my $x = $i >> 1 & 1023;
        if    ($x == 0 || $x == 32) { setcr($d >> 2, $f[$a], $f[$b]) }
        elsif ($x == 12)  { $f[$d] = single($f[$b]) }
        elsif ($x == 72)  { $f[$d] = $f[$b] }
        elsif ($x == 40)  { $f[$d] = -$f[$b] }
        elsif ($x == 264) { $f[$d] = abs $f[$b] }
        elsif ($x == 15)  { my $v = $f[$b]; $v = 2147483647 if $v > 2147483647; $v = -2147483648 if $v < -2147483648; $f[$d] = unpack 'd>', pack 'NN', 0, int($v) & $M }
        else { $bad->() }
    }
    else { $bad->() }
    $r[$_] &= $M for ($d, $a);
    $pc = $next & $M;
}
print $out;
print "($steps instrucciones)\n";
exit($out =~ /^FIN fallos=0$/m ? 0 : 1);
