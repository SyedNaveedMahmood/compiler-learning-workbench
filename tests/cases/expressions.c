void show(int value) {
    println(value);
}

int main() {
    int a = 1, b = 4;
    float fraction = 3;
    double result;

    ++a;
    b--;
    show(a + b);
    println(a < b || !(b == 3));
    println(a > b && b != 0);

    result = fraction * 1.5;
    println(result);

    for (int i = 0; i < 3; ++i) {
        a = a + i;
    }
    println(a);
    return 0;
}
