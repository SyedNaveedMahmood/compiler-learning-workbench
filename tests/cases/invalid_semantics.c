int takes_int(int value) {
    return value;
}

int bad_global = takes_int(1);

int declared_only(int value);

void no_value() {
    return 1;
}

int main() {
    int data[3], x;
    float index = 1.5;
    int x;

    data[index] = 2;
    x = missing + 1;
    x = takes_int();
    x = declared_only(3);
    break;
    return 0;
}
