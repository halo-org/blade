/* The same C expression is compiled twice with different if-conversion settings. */
long subject(long secret, long left, long right) {
    return secret ? left : right;
}
