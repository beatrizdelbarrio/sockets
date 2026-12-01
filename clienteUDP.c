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
struct sockaddr_in dirLocal, dirRemota;
// Inicialización de las estructuras de dirección
memset(&dirLocal, 0, sizeof(struct sockaddr_in));
memset(&dirRemota, 0, sizeof(struct sockaddr_in));
// Configuración de la dirección local
dirLocal.sin_family = AF_INET;
dirLocal.sin_port = htons(0); // Puerto 0 para que el sistema asigne un puerto disponible, porque es un cliente UDP
dirLocal.sin_addr.s_addr = INADDR_ANY;

char datos[512];
int s;
int errcode;
struct addrinfo hints, *res;
// Creación del socket UDP
s= socket(AF_INET, SOCK_DGRAM, 0);
if(s==-1){
    perror("Error al crear el socket");
    exit(1);
}
// Enlace del socket a la dirección local
if(bind(s, (struct sockaddr *)&dirLocal, sizeof(struct sockaddr_in))==-1){
    perror("Error en el bind, no se pudo asociar el socket");
    close(s);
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

while(1){
//rellenamos datos a envuia
printf("Introduce los datos a enviar: ");
printf("fin para terminar: ");
scanf("%s", datos);

char trama[512];
int longitud = snprintf(trama, sizeof(trama), "%s\r\n", datos);
if (longitud < 0 || longitud >= (int)sizeof(trama)) {
    printf("Datos demasiado largos\n");
    continue;
}

if (strcmp(datos, "fin") == 0) {
    sendto(s, trama, longitud, 0,
           (struct sockaddr *)&dirRemota,
           sizeof(dirRemota));
    break;
}

if(sendto(s, trama, longitud, 0, (struct sockaddr *)&dirRemota, sizeof(dirRemota))==-1){
    perror("Error al enviar los datos");
    close(s);
    exit(1);
}

socklen_t tamDirRemota = sizeof(struct sockaddr_in);
ssize_t recibidos = recvfrom(s, datos, sizeof(char) * 512, 0,
                             (struct sockaddr *)&dirRemota,
                             &tamDirRemota);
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