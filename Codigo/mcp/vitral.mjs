import { createInterface } from 'node:readline';
import { createConnection } from 'node:net';

const tools = [
  {name:'vitral_listar', description:'Lista comandos y su disponibilidad en el documento activo de Vitral.',
   inputSchema:{type:'object',properties:{},additionalProperties:false}},
  {name:'vitral_solicitar', description:'Solicita una acción de vitral_listar. El usuario debe aceptarla en Vitral. Puede abrir un diálogo sin aplicar aún el efecto.',
   inputSchema:{type:'object',properties:{id:{type:'string',pattern:'^(pixels|adjust|filter)\\.[a-z_]+$'}},required:['id'],additionalProperties:false}}
];

function request(command) {
  return new Promise((resolve,reject)=>{
    const socket=createConnection('\\\\.\\pipe\\VitralEditorV1');
    socket.setEncoding('utf8');
    socket.setTimeout(65000,()=>socket.destroy(new Error('timeout')));
    socket.once('connect',()=>socket.write(command+'\n'));
    let buffer='';
    socket.on('data',chunk=>{
      buffer+=chunk;
      if(buffer.length>65536) socket.destroy(new Error('response too large'));
      else if(buffer.includes('\n')){
        try { resolve(JSON.parse(buffer)); } catch(e){ reject(e); }
        socket.destroy();
      }
    });
    socket.on('error',reject);
    socket.once('close',()=>reject(new Error('closed')));
  });
}
const send=msg=>process.stdout.write(JSON.stringify({jsonrpc:'2.0',...msg})+'\n');
async function dispatch(msg){
  const {id,method,params={}}=msg;
  if(id===undefined)return;
  const fail=(code,message)=>send({id,error:{code,message}});
  if(msg.jsonrpc!=='2.0'||typeof method!=='string')return fail(-32600,'Invalid request');
  let result;
  switch(method){
    case 'initialize': {
      const versions=['2025-11-25','2025-06-18','2025-03-26','2024-11-05'];
      result={protocolVersion:versions.includes(params.protocolVersion)?params.protocolVersion:versions[0],
        capabilities:{tools:{}},serverInfo:{name:'vitral',version:'1.0.0'}};
      break;
    }
    case 'ping': result={}; break;
    case 'tools/list': result={tools}; break;
    case 'tools/call': {
      const args=params.arguments??{};
      let command;
      if(params.name==='vitral_listar'&&Object.keys(args).length===0) command='list';
      else if(params.name==='vitral_solicitar'&&typeof args.id==='string'&&Object.keys(args).length===1&&
        /^(pixels|adjust|filter)\.[a-z_]{1,48}$/.test(args.id)) command=args.id;
      else return fail(-32602,'Herramienta o argumentos no válidos');
      const reply=await request(command).catch(()=>({error:'Comprueba Funciones > Permitir MCP local en Vitral. Si la solicitud expiró, revisa el editor antes de repetirla.'}));
      result={content:[{type:'text',text:JSON.stringify(reply)}],isError:Boolean(reply.error)||reply.invocada===false};
      break;
    }
    default: return fail(-32601,'Method not found');
  }
  send({id,result});
}
for await(const line of createInterface({input:process.stdin,crlfDelay:Infinity})){
  let msg;
  try{msg=JSON.parse(line);}
  catch{send({id:null,error:{code:-32700,message:'Parse error'}});continue;}
  try{await dispatch(msg);}
  catch{send({id:msg?.id??null,error:{code:-32600,message:'Invalid request'}});}
}
