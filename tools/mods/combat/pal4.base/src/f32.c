// The input is a signed HP delta, not an integer damage amount.
// Strip only the float sign bit and preserve every mantissa bit.
static int absolute_bits(int bits) {
    return bits & 0x7fffffff;
}

int magnitude_bits(int signed_delta) {
    return absolute_bits(signed_delta);
}
