/*
**Fichero: servidor.c
**Autores:
**Beatriz del Barrio González DNI 70830751C
**Camila Escobar Concha PASAPORTE AZ041516
*/

#include <sys/types.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <netdb.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <sys/wait.h>


#define PUERTO 7083
#define TAM_BUFFER 65507 //tam aximo que cabe en UDP mrnos los 8 de cab udp y 20 de cb ip

int FIN = 0;
void finalizar(int sig) { //manejador sgint y sigterm, si llega alguna salta aqui
    printf("Servidor finalizando...\n"); //esto nunca se imprime pq nunca llega y pq el servidor es un daemon
    FIN = 1; //para el while , pero es redunate ya que el exit(0), lo corta antes de que el while llegue al final 
    exit(0); // aqui el sistema cierra los cokets por nostras , y libera el puerto 7083
    // exit(0) para garantiar que si la senal llega antes de que empiece a dormir el select, no se quede ahi esperando a otro cliente y siga con la ejecucion de ese ultimo cliente en lugar de terminarla 
} 
void alarma(int sig) { //solo se usa en tcp y es paa que se cierre despues de los 5 segundos 
    printf("timeout: cierro la conexión\n");
    exit(0);
} //se pone antes del recv alarm(5) si el cliente no envia nada en 5s el rcv se interrumpe, entra en alarma 
//cuando hacemos fork el hijo hereda estas handlres, y por eso con killall la senal llega al apdre ya los hijos y todos ejecutan finalizar
//funciona tambien sin manejador el SIGALARM, epro no imprime nada 

//escribe una línea en peticiones.log
void escribirLog(struct sockaddr_in *dir, char *protocolo, char *objeto, char *resultado) {
    // recibe un *dir puntero a la dir del cliente (IP y puerto). puntero para no copiar todoa la estructura, en tcp viene de accept y en udp de recv from
    // protocolo: a ver si es udp o tcp
    //objeto: el fichero pedido
    //resultado: OK, "error 404", etc
    FILE *ficheroLog;
    time_t timevar;    // segundos desde 1970                   
    char *fecha; // apunta al texto de la fecha
    char host[256]; //donde getnameinfo va guardar el nombre del host

    time(&timevar); //rellena timevar con la hora actual
    fecha = ctime(&timevar); //convierte esa fecha en una leible, y devuelve un puntero a un buffer interno de la libreria            
    fecha[strlen(fecha) - 1] = '\0';      // quitamos el \n del final y ponemos un \0 para que no se parta la linea del log 


    // nombre del host; si no se puede, la IP en formato decimal punto
    //getname info hace una consulta DNS inversa, de la IP va sacar el nombre 
    if (getnameinfo((struct sockaddr *)dir, sizeof(*dir), host, sizeof(host), NULL, 0, 0) != 0) {
        inet_ntop(AF_INET, &(dir->sin_addr), host, sizeof(host));  
    }
    //recibe esa dir con su cast a struct sockadrr * porque la funcion es generica
    //su tam
    // el buffer en donde va guardare l nombre
    //el tam de ese buffer
    //nULL pq no queremos el nombre del servicio/puerto
    //0 flags 
    //devuelve 0 si ha funcionado. 
    //si falla entra en el if 
    //inet_ntop pone en host la IP en texto, para que haya algo escrito ahi 

    ficheroLog = fopen("peticiones.log", "a");    // abrir para añadir, en modo append, escribir al final y crearlo sino existe
    if (ficheroLog != NULL) {
        fprintf(ficheroLog, "%s | %s | %s | %s | %d | %s | %s\n",
                fecha, host, inet_ntoa(dir->sin_addr), protocolo,
                ntohs(dir->sin_port), objeto, resultado);
        fclose(ficheroLog);                       // cerrar siempre para evitar varios procesos hijos escribiendo a la vez 
    }
}


int main(int argc, char *argv[]) {   

    int ls, sUDP, sNuevo;
    //ls solo recibe conexiones nuevas, nunca intercambia datos
    //sUDP: como en UDP no hay "conexion" el mismo socket recibe y responde
    //sNuevo: el socket que devuelve accept para hablar con un cliente TCP concreto
    struct sockaddr_in dirLocalTCP,dirLocalUDP, dirRemota;
    //dirLocales: direccion propia (IP + puerto), de cada socket
    //la del cliente que, rellenan accept y recvfrom en tcp y udp respectiuvamente 
    
    socklen_t tamDirRemota; // se usa en el accept 
    char datos[TAM_BUFFER]; //aqui guardamos lo que recibimos, la peticion del cliente: GET /...
    ssize_t recibidos;
    char *linea, *orden, *fichero;
    struct sigaction sa;
    pid_t pid;
    fd_set conjunto;
    FILE *f;
    char ruta[256];
    char cuerpo[TAM_BUFFER -1024]; // contenido del fichero, restamos 1024 para dejar sitio a las cabeceras. El contenido del html
    char respuestaHTTP[TAM_BUFFER]; //respuesra completa : cabeceras + linea en blanco + cuerpo
    //lo que send manda por el socket es respuestaHTTP
    int leidos, seguir, cierre;
    char conexion[80];

    //creamos el ls socket de TCP
    ls = socket(AF_INET, SOCK_STREAM, 0);  
    //AF_INET es que es familia IPv4
    //stream es tcp
    //0 para que el sistema elija el protocolo por defecto de esa combinaicon


    if (ls == -1) { // devuelve un numero descriptor
        perror("Error al crear el socket TCP");
        exit(1);
    }
    //Dar valor a la dirLocalTCP
    memset(&dirLocalTCP, 0, sizeof(dirLocalTCP)); //pone la estructura a 0
    //sockaddrr_in tiene un relleno interni sin_zero que debe valer 0, sino lo pnemos tendria basura de pila y podria fallar el bind
    dirLocalTCP.sin_family = AF_INET;
    dirLocalTCP.sin_port = htons(PUERTO); //pone nuestro puerto en orden de red
    dirLocalTCP.sin_addr.s_addr = INADDR_ANY; //cualquier IP de esta maquina, para que funcione cliente localhost o cliente nogal 


    //asociamos el socket TCP a la dirección local
    if(bind(ls, (struct sockaddr *)&dirLocalTCP, sizeof(dirLocalTCP)) == -1) { //asigna ls a PUERTO, para que no lo asocie a un puerto efimero random 
    //sin el bind ningun cliente sabria donde llamar
    //sin el bind el cliente si puede funcionar pero el servidor necesita un puerto conocido
    //si falla o sea que devuelve -1 puede ser por que el puerto esta en uso, es decir ya hay un servidor en ese puerto
        perror("Error en el bind del socket TCP");
        close(ls); //se debe cerrar el socket antes de salir
        exit(1);
    }
    //ponemos el socket TCP en modo escucha
    tamDirRemota = sizeof(struct sockaddr_in); // se prepara para usar en accept, ya que la usa como variable de entrada y salida
    //le decimos con este valor que cabamos de darle cuanto espacio hay en dirRemota y accept nos devuelve cuanto realmente ha usado

    if(listen(ls, 5) == -1) { //convierte ls en un socket pasivo, empiezza a aceptar conexiones
    //el 5 indica el tamano de la cola de espera, cuantas conexiones ya estblecidas pueden esperar a que hagamos accept
    //el 6to cliente debe reintentar 
    //sin el listen el accept falla y los clientes recibirian un connection refused
        perror("Error en listen");
        close(ls);
        exit(1);
    }
    
    //creamos el socket UDP
    sUDP = socket(AF_INET, SOCK_DGRAM, 0);
    if (sUDP == -1) {
        perror("Error al crear el socket");
        return 1;
    }
    //Dar valor a la dirLocalUDP
    memset(&dirLocalUDP, 0, sizeof(dirLocalUDP));
    dirLocalUDP.sin_family = AF_INET;
    dirLocalUDP.sin_port = htons(PUERTO);
    dirLocalUDP.sin_addr.s_addr = INADDR_ANY;

    // Enlace del socket al puerto 7083
    if (bind(sUDP, (struct sockaddr *)&dirLocalUDP, sizeof(dirLocalUDP)) == -1) {
        perror("Error en el bind");
        close(ls);
        close(sUDP);
        return 1;
    }

    int mayor; //para select, ya que select recibe mayor +1 
    //para decirle al select, mira los descriptores de 0 al mayor
    //si pasamos un numeor que no es el mayor podria ignorar cosas
    mayor = ls;
    if(sUDP > mayor) {
        mayor = sUDP;
    }   

    //configuramos las señales para finalizar el servidor
    sa.sa_handler = finalizar; //funcion a ejecutar ante una senal
    sigemptyset(&sa.sa_mask); // senales que se bloquean mientras corre el manejador, dejamos vacia
    sa.sa_flags = 0;
    sigaction(SIGINT, &sa, NULL); //registrando el manejador   
    sigaction(SIGTERM, &sa, NULL);//registando el manejador
    signal(SIGCHLD, SIG_IGN);// para no tener hijos zombies 

    printf("Servidor TCP y UDP esperando en el puerto %d...\n", PUERTO); //antes de volverse daemon

    //modo daemon, proceso que corre en segundo plano
    setpgrp(); //grupo de procesos nuevo con este proceso como lider, para que el servidor deje de depender del grupo de procesos de la terminal
    switch(fork()){
        case -1:
            perror("Error al crear el daemon");
            close(ls);
            close(sUDP);
            exit(1);
        case 0:
            break; //es el hijo, hace break y sigue el programa, el daemon
        default: //el padre cierra los sockets ya que el hijo tiene su propia copia
            close(ls);
            close(sUDP);
            return 0; //el padre termina para poder devolver la consola
    }
    //importante: el socket, bind y listen tiene que estar antes del fork para que si el puerto esta ocupado el error salga por pantalla 


    //bucle hasta que se reciba la señal de finalización
    while (!FIN) { //repeticion de : esperar, atender, volver a esperar
        //configuramos el conjunto de descriptores(sockets) para select
        FD_ZERO(&conjunto);  //vaciar la lista
        FD_SET(ls, &conjunto); //meter ls en el conjunto
        FD_SET(sUDP, &conjunto); //mete sUDP en el conjunto
        //se hace en cada vuelva porue select modifica el conjunto
        //al volver deja solo los descriptores que tienen actividad, y si no lo volvemos a rellenar, no veriamos lo socekts no activados

        //esperamos a que haya actividad en alguno de los sockets
        if (select(mayor + 1, &conjunto, NULL, NULL, NULL) == -1) {
            // mayor +1 : rango de descriptores a mirar
            // conjunto vigilado para lectura (solo nos interesa saber cuando llega algo)
            //escritura y excepciones a null
            //select es una forma de esperar en varios sockets a lavez en vez de bloquearse en uno
            //garantiza que el siguiente accept no se quede esperando
            if(FIN==0){
                perror("Error en select");
            }
            break;

        }
    
        //comprobamos cual es el que está activo
        if (FD_ISSET(ls, &conjunto)) { //en un ls si esta listo para lectura es que hay una conexion esperando
        //FD_ISSET para ver cual tiene actividad
            //aceptamos la conexión TCP entrante
            //saca de la cola una conexion ya establecida y devuelve un socekt nuevo dedicado a ese cliente
            //ls sigue escuchando
            sNuevo = accept(ls, (struct sockaddr *)&dirRemota, &tamDirRemota);
            //en dirRemota se guarda la IP y el puerto del cliente
            if (sNuevo == -1) {
                perror("Error en accept");
            }else{
                printf("Conexión TCP entrante desde %s:%d\n", inet_ntoa(dirRemota.sin_addr), ntohs(dirRemota.sin_port));
                fflush(stdout); //vacia el buffer de pantalla anres del fork para ni duplicar texto pendiente
                //creamos un proceso hijo para atender la conexión TCP
                pid = fork(); //para que el padre vuelva a select y siga aceptando
                //un proceso hijo por cliente
                switch (pid) {
                    case -1:
                        perror("Error en fork");
                        close(sNuevo);
                        break;
                    case 0:
                        //proceso hijo
                        close(ls); //el hijo no acepta conexiones, si no cerramos, al matar al mpadre el puerto seuiria ocupado por los hijos
                        close(sUDP); //ni udp
                        signal(SIGALRM, alarma); //timeout solo en el hijo
                        seguir = 1;
                        while(seguir) {
                            //ponemos un timeout de 5 segundos para recibir la petición HTTP
                            alarm(5);  
                            //recibimos la petición HTTP del cliente
                            recibidos = recv(sNuevo, datos, sizeof(datos)-1, 0);
                            //snuveo, el socket de ese cliente, los datos recibidos, el -1 para dar sitio al \0
                            //recibidos es el numero de bytes que le llegaron con el recv
                            //el hijo duerme en esta funcion hasta que le entre algo

                            alarm(0); //desactivamos la alarma, ya que significa que el recv ha vuelto
                            if(recibidos <= 0) { // =0 signirifca que el cliente cerro la conexion(al acabar su fichero de ordenes)
                            //o =-1 que es error
                            //en ambos casos salimos del while 
                                seguir = 0;
                            } else {
                                //procesamos la petición HTTP 
                                datos[recibidos] = '\0'; //recibidos entrega bytes sueltos, no una cadena con \0, por lo que hay que guardarlos bien con su \0 del final que iria justo en esa pos
                            
                                //comprobamos que esta bien fotmada
                                //una peticion HTTP acaba en \r\n y luego \r\n para que sea valida
                                if(recibidos >=4 && strcmp(datos + recibidos - 4, "\r\n\r\n") == 0) {
                                    //vemos si si esta el \r\n\r\n
                                    //nosotras tratamos una peticion TCP partida en 2 rcv como mal formada, ya que nuestro cliente manda cada peticion de golpe
                                    printf("Petición recibida: \n%s",datos); //depuracion pq no se ve con daemon

                                    cierre =0; //para cerrar la peticion concreta de ese cliente 
                                    //buscamos la cabecera Connection para ver si el cliente quiere cerrar la conexión
                                    if(strstr(datos, "Connection: close") != NULL) {
                                        //strstr busca en datos ese texto, devuelve null sino
                                        cierre = 1;
                                        strcpy(conexion, "Connection: close\r\n"); //pone en conexion eso
                                    } else {
                                        strcpy(conexion, "Connection: keep-alive\r\nKeep-Alive: timeout=5\r\n");
                                    }


                                    //troceamos la petición en líneas y obtenemos la primera línea
                                    linea = strtok(datos, "\r\n");
                                    if (linea == NULL) {
                                        printf("Petición mal formada: \n");
                                        seguir = 0;
                                    } else {
                                        //obtenemos la orden y el fichero de la primera línea
                                        orden = strtok(linea, " "); 
                                        fichero = strtok(NULL, " ");
                                        if (orden == NULL || fichero == NULL) {
                                            printf("Petición mal formada: \n");
                                            seguir = 0;
                                        } else if(strcmp(orden, "GET") == 0) {
                                            //esta bien, es la orden GET
                                            printf("Orden: %s, Fichero: %s\n", orden, fichero);
                                            f = NULL;
                                            if((strlen(fichero) < 200)&&(strstr(fichero, "..") == NULL) ){
                                                //si el fichero es distinto de /, abrimos el fichero solicitado
                                                sprintf(ruta, "www%s", fichero); //consitruye la ruta dentro de ruta anadienodle www a lo que hay en fichero
                                                f = fopen(ruta, "r"); 
                                            }
                                            if(f == NULL){
                                                printf("Fichero no encontrado: %s\n", fichero);
                                                sprintf(cuerpo, "<html><body><h1>404 Not Found</h1></body></html>");
                                                sprintf(respuestaHTTP,
                                                        "HTTP/1.1 404 Not Found\r\n"
                                                        "Server: Servidor de Camila y Beatriz\r\n"
                                                        "%s"
                                                        "Content-Length: %d\r\n"
                                                        "\r\n"
                                                        "%s", conexion, (int)strlen(cuerpo), cuerpo);
                                                send(sNuevo, respuestaHTTP, strlen(respuestaHTTP), 0); //envia la respuesta HTTP
                                                escribirLog(&dirRemota, "TCP", fichero, "ERROR 404 Not Found");
                                            }else{
                                                leidos = fread(cuerpo, 1, sizeof(cuerpo) - 1, f); //lee y deja sitio para el \0, devuelve cuantos bytes leyo
                                                fclose(f); //cierra siempre 
                                                cuerpo[leidos] = '\0'; //le pone el \0

                                                sprintf(respuestaHTTP,
                                                        "HTTP/1.1 200 OK\r\n"
                                                        "Server: Servidor de Camila y Beatriz\r\n"
                                                        "%s"
                                                        "Content-Length: %d\r\n"
                                                        "\r\n",conexion, leidos);
                                                strcat(respuestaHTTP, cuerpo);
                                                send(sNuevo, respuestaHTTP, strlen(respuestaHTTP), 0);
                                                escribirLog(&dirRemota, "TCP", fichero, "OK");

                                            }
                                            if(cierre == 1){
                                                seguir = 0;
                                            }

                                        }else{
                                            printf("Orden no soportada: %s\n", orden);
                                            sprintf(cuerpo, "<html><body><h1>501 Not Implemented</h1></body></html>");
                                            sprintf(respuestaHTTP,
                                            "HTTP/1.1 501 Not Implemented\r\n"
                                            "Server: Servidor de Camila y Beatriz\r\n"
                                            "Connection: close\r\n"
                                            "Content-Length: %d\r\n"
                                            "\r\n"
                                            "%s", (int)strlen(cuerpo), cuerpo);
                                            send(sNuevo, respuestaHTTP, strlen(respuestaHTTP), 0);
                                            escribirLog(&dirRemota, "TCP", fichero, "ERROR 501 Not Implemented");
                                            seguir = 0;
                                        }
                                    }
                                } else {
                                    printf("Petición mal formada: \n");
                                    seguir = 0;
                                } 
                            }
                        
                        }   
                        //cuando se cierra la conexión TCP, el proceso hijo cierra el socket y termina
                        close(sNuevo);
                        exit(0);

                        default:
                            //proceso padre
                            close(sNuevo); //el padre no habla con el cliente asi que cierra su copia de snuevo
                            break; //vuelve arriba del while al select
                    }

            }
        } 
        
        //si está activo sUDP
        if(FD_ISSET(sUDP, &conjunto)) {
            tamDirRemota = sizeof(dirRemota);
            recibidos = recvfrom(sUDP, datos, sizeof(datos)-1, 0, (struct sockaddr *)&dirRemota, &tamDirRemota);
            //recvfrom rellan dirRemota cob la IP y puerto del remitente, para poder contestarle
            //tam dir remota es de entrada y salida tambien
            if (recibidos == -1) {
                perror("Error al recibir datos UDP");
            } else {
                datos[recibidos] = '\0';
                //la petición tiene que acabar en \r\n\r\n, igual que en TCP
                if(recibidos >= 4 && strcmp(datos + recibidos - 4, "\r\n\r\n") == 0) {
                    printf("Petición UDP recibida: \n%s", datos);

                    //en UDP no miramos el Connection del cliente: no hay conexión que cerrar
                    strcpy(conexion, "Connection: keep-alive\r\nKeep-Alive: timeout=5\r\n");

                    linea = strtok(datos, "\r\n");
                    if (linea == NULL) {
                        printf("Petición UDP mal formada\n");
                    } else {
                        orden = strtok(linea, " "); 
                        fichero = strtok(NULL, " "); 
                        if (orden == NULL || fichero == NULL) {
                            printf("Petición UDP mal formada\n");
                        } else if(strcmp(orden, "GET") == 0) {
                            //esta bien, es la orden GET
                            printf("Orden UDP: %s, Fichero: %s\n", orden, fichero);

                            f = NULL;
                            if((strlen(fichero) < 200)&&(strstr(fichero, "..") == NULL) ){
                                //si el fichero es distinto de /, abrimos el fichero solicitado
                                sprintf(ruta, "www%s", fichero);
                                f = fopen(ruta, "r");
                            }

                            if (f == NULL) { //404
                                printf("Fichero no encontrado: %s\n", fichero);
                                sprintf(cuerpo, "<html><body><h1>404 Not Found</h1></body></html>");
                                sprintf(respuestaHTTP,
                                        "HTTP/1.1 404 Not Found\r\n"
                                        "Server: Servidor de Camila y Beatriz\r\n"
                                        "%s"
                                        "Content-Length: %d\r\n"
                                        "\r\n"
                                        "%s", conexion, (int)strlen(cuerpo), cuerpo);
                                escribirLog(&dirRemota, "UDP", fichero, "ERROR 404 Not Found");
                            } else { //200
                                leidos = fread(cuerpo, 1, sizeof(cuerpo) - 1, f);
                                fclose(f);
                                cuerpo[leidos] = '\0';

                                sprintf(respuestaHTTP,
                                        "HTTP/1.1 200 OK\r\n"
                                        "Server: Servidor de Camila y Beatriz\r\n"
                                        "%s"
                                        "Content-Length: %d\r\n"
                                        "\r\n", conexion, leidos);
                                strcat(respuestaHTTP, cuerpo);
                                 escribirLog(&dirRemota, "UDP", fichero, "OK");
                            }

                            //UDP necesita sendto y la dirección del cliente
                            //aqui el sUDP no esta unido a un cliente a diferencia de sNuevo(TCP)
                            //Asi que necesitamos la dir remota 
                            if(sendto(sUDP, respuestaHTTP, strlen(respuestaHTTP), 0, (struct sockaddr *)&dirRemota, tamDirRemota) == -1) {
                                perror("Error al enviar la respuesta UDP");
                            }

                        } else { //501
                            printf("Orden UDP no soportada: %s\n", orden);
                            sprintf(cuerpo, "<html><body><h1>501 Not Implemented</h1></body></html>");
                            sprintf(respuestaHTTP,
                                    "HTTP/1.1 501 Not Implemented\r\n"
                                    "Server: Servidor de Camila y Beatriz\r\n"
                                    "Connection: close\r\n"
                                    "Content-Length: %d\r\n"
                                    "\r\n"
                                    "%s", (int)strlen(cuerpo), cuerpo);
                            if(sendto(sUDP, respuestaHTTP, strlen(respuestaHTTP), 0, (struct sockaddr *)&dirRemota, tamDirRemota) == -1) {
                                perror("Error al enviar la respuesta UDP");
                            }
                             escribirLog(&dirRemota, "UDP", fichero, "ERROR 501 Not Implemented");
                        }
                    }
                } else {
                    printf("Petición UDP mal formada\n");
                }
            }
        }
    }

    //el servidor termina al recibir sigint o sigterm
    printf("Servidor finalizando...\n");
    close(ls);
    close(sUDP);    
    return 0;

}