int calls = 0;

int fibonacci(int n) {
    calls++;
    if (n < 2) {
        return n;
    }
    return fibonacci(n - 1) + fibonacci(n - 2);
}

int main() {
    int value = 4;
    {
        int value = 9;
        println(value);
    }
    println(value);
    println(fibonacci(8));
    println(calls);
    return 0;
}
