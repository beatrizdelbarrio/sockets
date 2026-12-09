/*
**Fichero: cliente.c
**Autores:
**Beatriz del Barrio González DNI 70830751C
**Camila Escobar Concha PASAPORTE AZ041516
*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <netdb.h>

#define PUERTO 7083
#define TAM_BUFFER 65507 

int main(int argc, char *argv[]) {
    FILE *f, *ficheroSalida; //f es el fich de ordenes y fsalida es los numeros.txt esos que nos salen
    char contenido[4096];     // aqui se lee todo el fichero de órdenes
    char *lineas[50];     //50 punteros,uno por linea que apuntan dentro de contenido    
    char *linea; //para trocear
    int leidos, numLineas, i; //contadores 
    int s; //el socket
    struct sockaddr_in dirRemota, dirLocal; //dirRemota ahora es la dir del servidor, y dirLocal la nuestra para sacar el puerto efimero con getsockname
    struct addrinfo hints, *res; //para getaddrinfo para sacar el nombren del servidor
    socklen_t tamDirLocal;
    char peticion[5000]; //la peticion que montamos
    char cabeceraConexion[40]; 
    char *orden, *fichero, *keep; //los trozos de cada linea de ordenes
    char respuesta[TAM_BUFFER]; //donde llega lo que contesta el servidor
    char nombreFicheroSalida[100]; //nombre del ficehro de salida
    ssize_t recibidos, nBytes; //bytes recibidos
    int abierto; //1 socket abierto, 0 socket cerrado
    char *finalCabecera, *contLen; //para recibir la respuesta completa con Content-Lenght
    int total;


    //comprobar los parámetros: ./cliente host TCP|UDP ordenes.txt
    if (argc != 4) {
        //argv[0] = ./cliente
        //argv[1] = nogal o localhost
        //argv[2]= TCP o UDP
        //argv[3]= ordenes.txt 
        printf("Uso: %s host TCP|UDP ordenes.txt\n", argv[0]);
        exit(1);
    }
    if(strcmp(argv[2], "TCP") == 0 ) {
        s = socket(AF_INET, SOCK_STREAM, 0);
    }else if(strcmp(argv[2], "UDP") == 0 ) {
        s = socket(AF_INET, SOCK_DGRAM, 0);
    }else {
        printf("Error: el segundo parámetro debe ser TCP o UDP\n");
        exit(1);
    }

    if (s == -1) {
        perror("Error al crear el socket");
        exit(1);
    }
    //aqui ni hay bind, ya que el cliente no necesita un puerto conocido por que nadie le va a llamar
    //el sistema le asigna un puerto efimero automaticamente al hacer connect(TCP) o en el primer sendto de UDP
    //ese puerto efimero sera el nombre del fich de salida

    //resolver el host y conectar: 
    //el servidor se pasa como nombre o IP pero connect y sendto solo entienden direcciones numericas
    //hayb que ocnvertir nombre en IP

    //hints es una "plantilla de lo que queremos"
    //ponemis todo a 0, ya que los campos que no usamos deben valer 0.
    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_INET; //solo direcciones IPv4
    if(getaddrinfo(argv[1], NULL, &hints, &res) != 0) {
        //del nombre o ip que escribio el usuario
        // NULL pq no le pasamos el puerto ya que lo ponemos despues
        //deja el resultado en &res, una lista de direcciones que la propia funcion guarda en memoria
        printf("Error al resolver el host %s\n", argv[1]);
        close(s);
        exit(1);
    }

    //construir dir remota(la del servidor)

    memset(&dirRemota, 0, sizeof(dirRemota));
    dirRemota.sin_family = AF_INET;
    dirRemota.sin_port = htons(PUERTO);
    dirRemota.sin_addr = ((struct sockaddr_in *)res->ai_addr)->sin_addr; //la IP la sacamos de res
    // res->ai_adrr es una dir generica por eso le ponemos un cast de struct sockadrr_in para leer su campo sin_addr
    freeaddrinfo(res); //liberar la memoria que se reservo para la lista, pq ya hemos copiado la IP 

    if(strcmp(argv[2], "TCP") == 0 ) {

        if(connect(s, (struct sockaddr *)&dirRemota, sizeof(dirRemota)) == -1) {
            //inicia la conexion con el servidor 
            //la llamda espera hasta que termina
            //esta conexion es la que entra en la cola de listen en el servidor para esperar su accept 
            //aqui se asigna el puerto efimero al cliente
            perror("Error al conectar con el servidor");
            close(s);
            exit(1);
        }
        abierto = 1; // socket abierto
        printf("Conectado por TCP\n");    
    }else if(strcmp(argv[2], "UDP") == 0 ) {
        abierto = 1;
        printf ("Socket UDP creado\n");
    }else{
        printf("Error: el segundo parámetro debe ser TCP o UDP\n");
        exit(1);    
    }

    // abrir el fichero de ordenes y leerlo entero
    f = fopen(argv[3], "r");
    if (f == NULL) {
        perror("Error al abrir el fichero de órdenes");
        exit(1);
    }
    leidos = fread(contenido, 1, sizeof(contenido) - 1, f);
    fclose(f);
    contenido[leidos] = '\0'; //para que contenido sea una cadena de C valida

    //troceamos en líneas 
    numLineas = 0;
    linea = strtok(contenido, "\r\n");
    while (linea != NULL && numLineas < 50) { //<50npara que no se escriba fuera de las lienas 
        lineas[numLineas] = linea; //cada vuelta guarda en lineas[] el puntero a una linea 
        numLineas++;
        linea = strtok(NULL, "\r\n");
    }
    //priemero se guardan todas las lienas partidas en punteros y despues se trocea cada linea
    //por strtok 

    ficheroSalida = NULL;  //todavia no existe el fichde salida

    //comprobamos lo leído
    for (i = 0; i < numLineas; i++) {                       
        orden = strtok(lineas[i], " "); 
        fichero = strtok(NULL, " ");                         
        keep = strtok(NULL, " ");                           

        if (orden == NULL || fichero == NULL) {
            printf("Orden mal escrita: %s\n", lineas[i]);
        } else {
            if (keep != NULL && strcmp(keep, "k") == 0) {
                strcpy(cabeceraConexion, "Connection: keep-alive\r\n");
            } else if (keep != NULL && strcmp(keep, "c") == 0) {
                strcpy(cabeceraConexion, "Connection: close\r\n");
            } else {
                strcpy(cabeceraConexion, "");               
            }

            sprintf(peticion, "%s %s HTTP/1.1\r\nHost: %s\r\n%s\r\n",orden, fichero, argv[1], cabeceraConexion);

        if((strcmp(argv[2], "TCP") == 0 ) && abierto == 0) { //solo entra en tcp si abierto=0 , es decir si la conexion anterior se cerro
        //en TCP hace falta reconectar por lo que hay que hacer un socket nuevo y un connect nuevo para cada conexion nueva
        //se reultiizila dirRemota asi que getaddrinfo no hace falta
    
            s = socket(AF_INET, SOCK_STREAM, 0);
            if (s == -1) {
                perror("Error al crear el socket");
                exit(1);
            }
            if(connect(s, (struct sockaddr *)&dirRemota, sizeof(dirRemota)) == -1) {
                perror("Error al conectar con el servidor");
                close(s);
                exit(1);
            }
            abierto = 1; // socket abierto  
            fprintf(ficheroSalida, "Reconectado por TCP\n");
        }

            if(strcmp(argv[2], "TCP") == 0 ) {
                send(s, peticion, strlen(peticion), 0);
                //el socket ya etsa unido al servidor y s emanda solo el strlen(peticion) no los 5000 bytes del array de peticion

            }else{
                sendto(s, peticion, strlen(peticion), 0, (struct sockaddr *)&dirRemota, sizeof(dirRemota));
                //aqui indicamos el destino en cada envio porque el socket no esta unido a nadie            
            }

            //debe ir despues del envio por UDP, ya que is preguntaramos por el puerto de UDP antes, aun no lo tendria asignado
            if(ficheroSalida == NULL) {
                tamDirLocal = sizeof(dirLocal);
                getsockname(s, (struct sockaddr *)&dirLocal, &tamDirLocal);
                //pregunta al sistema cual e s mi driLocal en ese sockt s? y rellena dirLocal con la IP y el puerto 
                //inversa a accept en servidor  que nos da la dir Remota

                sprintf(nombreFicheroSalida, "%d.txt", ntohs(dirLocal.sin_port)); //ntohs para que se entienda 
                ficheroSalida = fopen(nombreFicheroSalida, "w"); //w para crear fichero por peticion
                if (ficheroSalida == NULL) {
                    perror("Error al crear el fichero de salida");
                    exit(1);        
                }
            }

            fprintf(ficheroSalida, "Petición enviada:\n%s\n", peticion);

            if(strcmp(argv[2], "TCP") == 0 ) {
                recibidos = recv(s, respuesta, sizeof(respuesta)-1, 0);
            }else{
                recibidos = recvfrom(s, respuesta, sizeof(respuesta)-1, 0, NULL, NULL);
                //los NULL son : no me interesa saber quien contesta ya que ya sabemos que es el servidor 

            }

            if(recibidos <= 0){
                fprintf(ficheroSalida, "Error al recibir la respuesta del servidor\n");
                if(strcmp(argv[2], "TCP") == 0 ) {
                    close(s);
                    abierto = 0; // spara que la siguiente orden reconcete sola
                }
                
            }else{
                respuesta[recibidos] = '\0';
                if(strcmp(argv[2], "TCP")==0){
                    finalCabecera = strstr(respuesta, "\r\n\r\n");
                    contLen = strstr(respuesta, "Content-Lenght: ");
                    if((finalCabecera != NULL)&&(contLen != NULL)){
                        total = (int)(finalCabecera - respuesta) +4 + atoi(contLen +16); //lo que deria de llegar en total
                        while(recibidos<total){ //mientras falten bytes hacer mas recv
                            nBytes=recv(s, respuesta + recibidos, sizeof(respuesta)-1-recibidos, 0);
                            if(nBytes <= 0){
                                total = recibidos;
                            }else{
                                recibidos = recibidos +nBytes;
                            }
                        }
                        respuesta[recibidos] = '\0';
                    }


                }
                fprintf(ficheroSalida, "Respuesta recibida:\n%s\n", respuesta);
                if(strcmp(argv[2], "TCP") == 0 && strstr(respuesta, "Connection: close") != NULL) {
                    close(s);
                    abierto = 0; // socket cerrado
                }
            }
        }    


    }

    if(abierto ==1) { //en caso de que la ultima orden sea keep-alive o sin orden
        close(s); // en TCP al hacer close, el servidor se entera, su recv deveulve 0, el hijo pone seguir a 0 y termina 
    }
    if(ficheroSalida != NULL) {
        fclose(ficheroSalida);  //cerrar el ficehro de salida 
    }   
    return 0;
}
