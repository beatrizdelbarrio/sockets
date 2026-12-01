#include <sys/types.h>
#include <sys/socket.h>
#include <sys/errno.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <stdio.h>
#include <stdlib.h>
#include <signal.h>
#include <netdb.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#define PUERTO 7083

int main(int argc, char *argv[]) {   
// Declaración de las estructuras para la dirección local y remota
struct sockaddr_in dirRemota;
struct addrinfo hints, *res;
char datos[512];
int s;
int errcode;

memset(&dirRemota, 0, sizeof(struct sockaddr_in));

// Creación del socket TCP
s= socket(AF_INET, SOCK_STREAM, 0);
if(s==-1){
    perror("Error al crear el socket");
    exit(1);
}

//Rellenar dirRemota con la dirección del servidor
if (argc != 2) {
    fprintf(stderr, "Uso: %s <IP_o_hostname_del_servidor>\n", argv[0]);
    close(s);
    exit(1);
}

    dirRemota.sin_family = AF_INET;
        /* Get the host information for the server's hostname that the
         * user passed in.
         */
      memset (&hints, 0, sizeof (hints));
      hints.ai_family = AF_INET;
      errcode = getaddrinfo(argv[1], NULL, &hints, &res);
      if (errcode != 0) {
          fprintf(stderr, "%s: No es posible resolver la IP de %s\n",
                  argv[0], argv[1]);
          close(s);
          exit(1);
      } else {
          dirRemota.sin_addr = ((struct sockaddr_in *) res->ai_addr)->sin_addr;
      }
      freeaddrinfo(res);
      dirRemota.sin_port = htons(PUERTO);

//conectamos con el servidor 

if(connect(s, (struct sockaddr *)&dirRemota, sizeof(struct sockaddr_in))==-1){
    perror("Error al conectar con el servidor");
    close(s);
    exit(1);
}

// Enviar y recibir datos
while(1){

    //rellenamos datos a envuia
    printf("Introduce los datos a enviar: ");
    printf("fin para terminar: ");
    scanf("%511s", datos);

    char trama[512];
    int longitud = sprintf(trama, "%s\r\n", datos);
    if (longitud < 0 || longitud >= (int)sizeof(trama)) {
        printf("Datos demasiado largos\n");
        continue;
    }

    if (strcmp(datos, "fin") == 0) {
        send(s, trama, longitud, 0);
        break;
    }

    if(send(s, trama, longitud, 0)==-1){
        perror("Error al enviar los datos");
        close(s);
        exit(1);
    }

    
    ssize_t recibidos = recv(s, datos, sizeof(char) * 512, 0);
    if (recibidos == -1) {
        perror("Error al recibir los datos");
        close(s);
        exit(1);
    }

    if (recibidos >= 2 && datos[recibidos - 2] == '\r' && datos[recibidos - 1] == '\n') {
        printf("Respuesta del servidor: %.*s\n", (int)(recibidos - 2), datos);
    } else {
        printf("Respuesta mal formada: %.*s\n", (int)recibidos, datos);
    }

}

close(s);
}