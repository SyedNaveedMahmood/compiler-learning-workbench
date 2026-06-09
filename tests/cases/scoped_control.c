int main() {
    int value = 1;

    if (1)
        int value = 2;

    println(value);

    if (1)
        if (0)
            println(99);
        else
            println(2);

    switch (2) {
        case 1:
            int local = 5;
            println(local);
            break;
        case 2:
            int local = 7;
            println(local);
            break;
        default:
            println(0);
    }
    return 0;
}
