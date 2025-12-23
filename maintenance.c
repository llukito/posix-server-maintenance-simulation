#include "maintenance.h"
#include <stdlib.h>
#include "supervisor.h"

#include <pthread.h>
#include <semaphore.h>
#include <stdbool.h>
#include <string.h>


typedef struct {
    pthread_mutex_t Desklock; // prevents this data, every desk has its own
    bool in_process; // false at start
    bool done;  // false at start
    bool hardware_done; // false at start
} deskData;

typedef struct {
    sem_t softWaits;    // initially 0 // softs wait for hardware signal
    sem_t hardwareWaits; // initially num_tables // controls ho many people go into room
    deskData* deskInfo; // we can ready desk info from here
    int num_tables; // num_tables
    pthread_mutex_t lock; // protects data, such as deskInfo, hard_left and soft_left
    int hard_left; // num_tables at start, if it gets 0, hardware is done
    int soft_left; // num_tables at start, if it gets 0, software is done
    int software_team_size; // we need this to tell everyone work is over at last
} roomContext;

typedef struct {
    int id;
    roomContext* room;
} WorkerArg;

void* hardwaresWork(void* arg_t){
    WorkerArg* arg = (WorkerArg*)arg_t;
    roomContext* room = arg->room;

    while(true){
        pthread_mutex_lock(&room->lock);// for simplicity use one lock for this variable too, but of course i could have different one for this
        if(room->hard_left == 0){
            pthread_mutex_unlock(&room->lock);
            break;
        }
        pthread_mutex_unlock(&room->lock);

        sem_wait(&arg->room->hardwareWaits); // its like, can i go to the room
        
        HardwareWorkerEnterRoom(arg->id);

        // we have to find computer which needs hardware maintenance (i know there is at least one)
        int i = 0;
        for(; i < room->num_tables; i++){ // i can safely access room_tables cause it never changes
            pthread_mutex_lock(&room->deskInfo[i].Desklock);
            if(!room->deskInfo[i].hardware_done && !room->deskInfo[i].in_process){
                room->deskInfo[i].in_process = true;
                pthread_mutex_unlock(&room->deskInfo[i].Desklock);
                break;
            }
            pthread_mutex_unlock(&room->deskInfo[i].Desklock);
        }

        if (i == room->num_tables) {
            HardwareWorkerLeaveRoom(arg->id); // tell supervisor you're out
            sem_post(&arg->room->hardwareWaits); // release the room permit
            break; 
        }

        HardwareWorkerStartSettingUpComputer(arg->id, i);

        pthread_mutex_lock(&room->deskInfo[i].Desklock);
        room->deskInfo[i].hardware_done = true;
        room->deskInfo[i].in_process = false;
        pthread_mutex_unlock(&room->deskInfo[i].Desklock);

        pthread_mutex_lock(&room->lock);
        room->hard_left--;
        pthread_mutex_unlock(&room->lock);

        HardwareWorkerFinishedSettingUpComputer(arg->id, i);

        // only one worked will be able to do this
        pthread_mutex_lock(&room->lock);
        if(room->hard_left == 0){
            AllComputerHardwareIsSetUp(arg->id);
        }
        pthread_mutex_unlock(&room->lock);

        HardwareWorkerLeaveRoom(arg->id);

        sem_post(&arg->room->hardwareWaits);  // lets other ones go to the room
        sem_post(&arg->room->softWaits);  // tells softwares that one comp is already ready for soft maintenance
    }

    return NULL;
}

void* softwaresWork(void* arg_t){
    WorkerArg* arg = (WorkerArg*)arg_t;
    roomContext* room = arg->room;

    while(true){
        pthread_mutex_lock(&room->lock);// for simplicity use one lock for this variable too, but of course i could have different one for this
        if(room->soft_left == 0){
            pthread_mutex_unlock(&room->lock);
            break;
        }
        pthread_mutex_unlock(&room->lock);

        sem_wait(&arg->room->softWaits); // its like, can i go to the room
        
        SoftwareWorkerEnterRoom(arg->id);

        // we have to find computer which needs hardware maintenance (i know there is at least one)
        int i = 0;
        for(; i < room->num_tables; i++){ // i can safely access room_tables cause it never changes
            pthread_mutex_lock(&room->deskInfo[i].Desklock);
            if(room->deskInfo[i].hardware_done && !room->deskInfo[i].in_process 
                && !room->deskInfo[i].done){

                room->deskInfo[i].in_process = true;
                pthread_mutex_unlock(&room->deskInfo[i].Desklock);
                break;
            }
            pthread_mutex_unlock(&room->deskInfo[i].Desklock);
        }

        if (i == room->num_tables) {
            SoftwareWorkerLeaveRoom(arg->id); // tell supervisor you're out
            break; 
        }

        SoftwareWorkerStartInstallingSoftware(arg->id, i);

        pthread_mutex_lock(&room->deskInfo[i].Desklock);
        room->deskInfo[i].done = true;
        room->deskInfo[i].in_process = false;
        pthread_mutex_unlock(&room->deskInfo[i].Desklock);

        pthread_mutex_lock(&room->lock);
        room->soft_left--;
        pthread_mutex_unlock(&room->lock);

        SoftwareWorkerFinishedInstallingSoftware(arg->id, i);

        // only one worked will be able to do this
        pthread_mutex_lock(&room->lock);
        if(room->soft_left == 0){
            AllComputerSoftwareIsInstalled(arg->id);
            // if too many softs were waiting, then we have to tell them that we 
            // are over and no reason to wait anymore, so for safety, we will post
            // softWait for software_team_size times-1 ( wors case)
            for(int j = 0; j < room->software_team_size-1; j++){
                sem_post(&room->softWaits);
            }
        }
        pthread_mutex_unlock(&room->lock);

        SoftwareWorkerLeaveRoom(arg->id);
    }

    return NULL;
}

void SetUpServerRoom(int num_tables, int hardware_team_size,
		     int software_team_size)
{   
    // shared deskInfo
    deskData deskInfo[num_tables];
    for(int i = 0; i < num_tables; i++){
        deskInfo[i].in_process = false;
        deskInfo[i].done = false;
        deskInfo[i].hardware_done = false;
        pthread_mutex_init(&deskInfo[i].Desklock, NULL);
    }

    // shared roomContext
    roomContext room;
    sem_init(&room.softWaits, 0, 0);
    sem_init(&room.hardwareWaits, 0, num_tables);
    room.deskInfo = deskInfo;
    room.num_tables = num_tables;
    pthread_mutex_init(&room.lock, NULL);
    room.hard_left = num_tables;
    room.soft_left = num_tables;
    room.software_team_size = software_team_size;

    pthread_t hardwares[hardware_team_size];
    WorkerArg hardArgs[hardware_team_size];

    for(int i = 0; i < hardware_team_size; i++){
        hardArgs[i].id = i;
        hardArgs[i].room = &room;
        pthread_create(&hardwares[i], NULL, hardwaresWork, &hardArgs[i]);
    }

    pthread_t softwares[software_team_size];
    WorkerArg softArgs[software_team_size];

    for(int i = 0; i < software_team_size; i++){
        softArgs[i].id = i;
        softArgs[i].room = &room;
        pthread_create(&softwares[i], NULL, softwaresWork, &softArgs[i]);
    }

    for(int i = 0; i < hardware_team_size; i++){
        pthread_join(hardwares[i], NULL);
    }

    for(int i = 0; i < software_team_size; i++){
        pthread_join(softwares[i], NULL);
    }

    // destroy stuff
    for(int i = 0; i < num_tables; i++){
        pthread_mutex_destroy(&deskInfo[i].Desklock);
    }

    sem_destroy(&room.softWaits);
    sem_destroy(&room.hardwareWaits);
    pthread_mutex_destroy(&room.lock);
}