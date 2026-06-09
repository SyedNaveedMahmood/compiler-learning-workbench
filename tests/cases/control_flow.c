int choose(int n) {
    if (n < 0)
        return -1;
    else if (n == 0)
        return 0;
    else
        return 1;
}

double mean(double a, double b) {
    return (a + b) / 2;
}

int main() {
    int i, total = 0;

    for (i = 0; i < 10; i++) {
        if (i == 2) {
            continue;
        }
        if (i == 6) {
            break;
        }
        total = total + i;
    }

    println(total);
    println(choose(-4));
    println(choose(0));
    println(choose(9));
    println(mean(3, 6));
    return 0;
}
