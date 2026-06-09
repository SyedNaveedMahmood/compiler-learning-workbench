int add(int a, int b);

int factorial(int n) {
    int result = 1;
    while (n > 1) {
        result = result * n;
        n--;
    }
    return result;
}

int category(int value) {
    switch (value) {
        case 1:
            return 10;
        case 2:
            return 20;
        default:
            return 0;
    }
}

int main() {
    int values[5], i, sum = 0;
    char letter = 'A';

    for (i = 0; i < 5; i++) {
        values[i] = i + 1;
    }

    i = 0;
    do {
        sum = sum + values[i];
        i++;
    } while (i < 5);

    println(sum);
    printf(add(3, 4));
    println(factorial(5));
    println(category(2));
    println(letter);
    return 0;
}

int add(int a, int b) {
    return a + b;
}
