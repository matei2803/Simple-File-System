Introducere
    Aceasta aplicatie, alcatuita dintr-un client si un server, imi permite sa gestionez fisiere printr-o retea. 
    Pot efectua o serie de comenzi, cum ar fi listarea, descarcarea, incarcarea, stergerea, mutarea, actualizarea 
    si cautarea fisierelor pe un server.

Modulul client.c
    Realizez conexiunea cu serverul si accept intrarile de la utilizatori.
    Execut diverse operatiuni pe fisiere, cum ar fi listarea, descarcarea, incarcarea, stergerea, mutarea, actualizarea 
    si cautarea, in functie de comenzile primite.
Functionalitatile principale:
    handle_list(int socket_desc): Afisez lista de fisiere de pe server.
    handle_download(int socket_desc): Permit descarcarea unui fisier specificat de pe server.
    handle_upload(int socket_desc): Incarc un fisier pe server.
    handle_delete(int socket_desc): Sterg un fisier de pe server.
    handle_move(int socket_desc): Mut un fisier intr-o alta locatie pe server.
    handle_update(int socket_desc): Actualizez continutul unui fisier pe server.
    handle_search(int socket_desc): Caut pe server fisiere ce contin un anumit cuvant.

    Rulez clientul si introduc comenzi specifice.
    Procesez aceste comenzi si interactionez cu serverul pentru a indeplini cererile.
Modulul server.c
    Ascult si procesez cererile venite de la clienti.
    Execut operatiunile solicitate pe fisiere si raspund la cererile clientului.
Functionalitatile Principale:
    client_handler(void *socket_desc): Procesez cererile venite de la un client.
    Functii precum request_list, download_file, upload_file, delete_file, move_file, update_file, search_files: Execut 
    operatiunile specifice solicitate de client.
    main(void): Initiez serverul si gestionez conexiunile cu clientii.
    
    Initiez serverul, care incepe sa accepte cereri de la clienti.
    Pentru fiecare client conectat, deschid un nou fir de executie pentru a gestiona cererile individuale.

Configurare si Rulare:
    Pentru a utiliza aceasta aplicatie, am nevoie de un compilator C si de bibliotecile pentru socket-uri si threading. 
    Compilez codul separat pentru client si server.

Instructiuni de Compilare:
    Folosesc un compilator C pentru a compila fisierele client.c si server.c.
    Exemple de comenzi de compilare: gcc client.c -o client si gcc server.c -o server -lpthread (pentru sisteme Unix).
Instructiuni de Rulare:
    Incep prin a rula serverul.
    Apoi rulez clientul si interactionez cu serverul prin intermediul comenzilor.
