#include <iostream>
#include "../lib/Core/OccupancyLogic.cpp" // Test için doğrudan cpp dosyasını dahil ediyoruz

int main() {
    OccupancyLogic counter;

    std::cout << "Baslangic: " << counter.getCount() << " - Bos mu? " << (counter.isEmpty() ? "Evet" : "Hayir") << "\n";

    // 1 kişi giriyor
    counter.personEntered();
    std::cout << "Biri girdi. Sayi: " << counter.getCount() << "\n";

    // Limit testi (Hızlıca 9998 kişi daha ekleyelim)
    for(int i=0; i<9998; i++) {
        counter.personEntered();
    }
    
    std::cout << "9998 kisi daha girdi. Sayi: " << counter.getCount() << "\n";
    std::cout << "Kapasite dolu mu (FULL)? " << (counter.isFull() ? "FULL" : "Hayir") << "\n";

    // Bir kişi daha girmeye çalışsın (9999'u geçmemeli)
    counter.personEntered();
    std::cout << "Kapasite doluyken biri daha girmeyi denedi. Sayi: " << counter.getCount() << "\n";

    // Biri çıksın
    counter.personExited();
    std::cout << "Biri cikti. Sayi: " << counter.getCount() << " - FULL durumu: " << (counter.isFull() ? "FULL" : "Kapasite Var") << "\n";

    return 0;
}