let currentChatId = 'chat_default';
let currentUser = null;
let isGenerating = false;

// INICIALIZACIÓN
document.addEventListener('DOMContentLoaded', () => {
  VerificarSesion();
});

function VerificarSesion() {
  const token = localStorage.getItem('raven_token');
  const user = localStorage.getItem('raven_user');

  if (!token || !user) {
    document.getElementById('loginOverlay').style.display = 'flex';
    return;
  }

  fetch('/api/session', {
    headers: { 'Authorization': 'Bearer ' + token }
  })
  .then(res => res.json())
  .then(data => {
    if (data.status) {
      currentUser = user;
      document.getElementById('loginOverlay').style.display = 'none';
      document.getElementById('userNameLabel').textContent = user.toUpperCase();
      document.getElementById('avatarLetter').textContent = user.charAt(0).toUpperCase();
      CargarHistorial();
    } else {
      localStorage.removeItem('raven_token');
      document.getElementById('loginOverlay').style.display = 'flex';
    }
  })
  .catch(() => {
    document.getElementById('loginOverlay').style.display = 'none';
    currentUser = user || 'admin';
  });
}

function Login() {
  const u = document.getElementById('loginUser').value.trim();
  const p = document.getElementById('loginPass').value.trim();
  const err = document.getElementById('loginError');

  err.style.display = 'none';

  fetch('/api/login', {
    method: 'POST',
    headers: { 'Content-Type': 'application/json' },
    body: JSON.stringify({ user: u, pass: p })
  })
  .then(res => res.json())
  .then(data => {
    if (data.status && data.token) {
      localStorage.setItem('raven_token', data.token);
      localStorage.setItem('raven_user', u);
      currentUser = u;
      document.getElementById('loginOverlay').style.display = 'none';
      document.getElementById('userNameLabel').textContent = u.toUpperCase();
      document.getElementById('avatarLetter').textContent = u.charAt(0).toUpperCase();
      CargarHistorial();
    } else {
      err.textContent = data.message || 'Usuario o contraseña incorrectos.';
      err.style.display = 'block';
    }
  })
  .catch(() => {
    err.textContent = 'Error de conexión con el servidor C++20.';
    err.style.display = 'block';
  });
}

function Logout() {
  const token = localStorage.getItem('raven_token');
  if (token) {
    fetch('/api/logout', {
      method: 'POST',
      headers: { 'Authorization': 'Bearer ' + token }
    }).catch(() => {});
  }
  localStorage.removeItem('raven_token');
  localStorage.removeItem('raven_user');
  location.reload();
}

function AutoResize(textarea) {
  textarea.style.height = 'auto';
  textarea.style.height = Math.min(textarea.scrollHeight, 180) + 'px';
}

function HandleKeyDown(e) {
  if (e.key === 'Enter' && !e.shiftKey) {
    e.preventDefault();
    EnviarMensaje();
  }
}

function NuevoChat() {
  currentChatId = 'chat_' + Date.now();
  const container = document.getElementById('messagesContainer');
  container.innerHTML = `
    <div class="message-row raven">
      <div class="avatar-icon raven">🦅</div>
      <div class="message-content">
        <b>Nuevo chat iniciado</b><br>
        Estoy listo para tus consultas técnicas, arquitectónicas o médicas. ¿Qué deseas analizar?
      </div>
    </div>
  `;
  document.querySelectorAll('.chat-history-item').forEach(el => el.classList.remove('active'));
}

function CargarHistorial() {
  const token = localStorage.getItem('raven_token');
  fetch('/api/chats', {
    headers: { 'Authorization': 'Bearer ' + token }
  })
  .then(res => res.json())
  .then(chats => {
    const list = document.getElementById('chatHistoryList');
    if (!chats || chats.length === 0) {
      list.innerHTML = `<div style="padding:10px; color:var(--text-muted); font-size:12px;">Sin chats previos</div>`;
      return;
    }
    let html = '';
    chats.forEach(c => {
      html += `
        <div class="chat-history-item" onclick="AbrirChat('${c.id}')" id="chat_item_${c.id}">
          <span class="title">${c.titulo || 'Conversación'}</span>
        </div>
      `;
    });
    list.innerHTML = html;
  })
  .catch(() => {});
}

function AbrirChat(chatId) {
  currentChatId = chatId;
  document.querySelectorAll('.chat-history-item').forEach(el => el.classList.remove('active'));
  const activeEl = document.getElementById('chat_item_' + chatId);
  if (activeEl) activeEl.classList.add('active');

  const token = localStorage.getItem('raven_token');
  fetch(`/api/chats/messages?id=${chatId}`, {
    headers: { 'Authorization': 'Bearer ' + token }
  })
  .then(res => res.json())
  .then(messages => {
    const container = document.getElementById('messagesContainer');
    container.innerHTML = '';
    messages.forEach(m => {
      AppendMessageToUI(m.role, m.content);
    });
    container.scrollTop = container.scrollHeight;
  })
  .catch(() => {});
}

function RenderMarkdown(text) {
  if (!text) return '';
  // Escapar HTML básico
  let escaped = text
    .replace(/&/g, '&amp;')
    .replace(/</g, '&lt;')
    .replace(/>/g, '&gt;');

  // Bloques de código con botón de copiar
  escaped = escaped.replace(/```([a-zA-Z0-9_-]*)\n([\s\S]*?)```/g, (match, lang, code) => {
    return `<pre><button class="copy-btn" onclick="CopiarCodigo(this)">Copiar</button><code>${code.trim()}</code></pre>`;
  });

  // Código inline
  escaped = escaped.replace(/`([^`]+)`/g, '<code>$1</code>');

  // Negrita
  escaped = escaped.replace(/\*\*([^*]+)\*\*/g, '<b>$1</b>');

  // Cursiva
  escaped = escaped.replace(/\*([^*]+)\*/g, '<i>$1</i>');

  // Saltos de línea
  escaped = escaped.replace(/\n/g, '<br>');

  return escaped;
}

function CopiarCodigo(btn) {
  const code = btn.nextElementSibling.innerText;
  navigator.clipboard.writeText(code).then(() => {
    btn.textContent = '¡Copiado!';
    setTimeout(() => { btn.textContent = 'Copiar'; }, 2000);
  });
}

function AppendMessageToUI(role, content) {
  const container = document.getElementById('messagesContainer');
  const isUser = (role === 'user');

  const row = document.createElement('div');
  row.className = `message-row ${isUser ? 'user' : 'raven'}`;

  const avatar = document.createElement('div');
  avatar.className = `avatar-icon ${isUser ? 'user' : 'raven'}`;
  avatar.innerHTML = isUser ? '👤' : '🦅';

  const msgContent = document.createElement('div');
  msgContent.className = 'message-content';
  msgContent.innerHTML = isUser ? RenderMarkdown(content) : RenderMarkdown(content);

  row.appendChild(avatar);
  row.appendChild(msgContent);
  container.appendChild(row);
  container.scrollTop = container.scrollHeight;

  return msgContent;
}

function EnviarMensaje() {
  if (isGenerating) return;
  const textarea = document.getElementById('chatPrompt');
  const prompt = textarea.value.trim();
  if (!prompt) return;

  textarea.value = '';
  textarea.style.height = 'auto';

  // Pintar mensaje del usuario
  AppendMessageToUI('user', prompt);

  // Crear burbuja de Raven para respuesta
  const ravenBubble = AppendMessageToUI('raven', '<em>Analizando en la red neuronal...</em>');
  isGenerating = true;
  document.getElementById('btnSend').disabled = true;

  const token = localStorage.getItem('raven_token');

  fetch('/api/chat', {
    method: 'POST',
    headers: {
      'Content-Type': 'application/json',
      'Authorization': 'Bearer ' + token
    },
    body: JSON.stringify({
      prompt: prompt,
      chatId: currentChatId
    })
  })
  .then(res => res.json())
  .then(data => {
    isGenerating = false;
    document.getElementById('btnSend').disabled = false;
    if (data.status && data.response) {
      ravenBubble.innerHTML = RenderMarkdown(data.response);
      CargarHistorial();
    } else {
      ravenBubble.innerHTML = `<span style="color:#ef4444;">Error: ${data.message || 'No se pudo obtener respuesta de Raven Local.'}</span>`;
    }
    const container = document.getElementById('messagesContainer');
    container.scrollTop = container.scrollHeight;
  })
  .catch(err => {
    isGenerating = false;
    document.getElementById('btnSend').disabled = false;
    ravenBubble.innerHTML = `<span style="color:#ef4444;">Error de comunicación con el motor C++20: ${err.message}</span>`;
  });
}

// ============================================================================
// CASAOS SOVEREIGN DRIVE CLIENT (C++20 NATIVO)
// ============================================================================
let currentDrivePath = '';

function CambiarVista(vista) {
  const tabChat = document.getElementById('tabChat');
  const tabDrive = document.getElementById('tabDrive');
  const viewChat = document.getElementById('viewChat');
  const viewDrive = document.getElementById('viewDrive');
  const sidebarChatHeader = document.getElementById('sidebarChatHeader');
  const topbarTitle = document.getElementById('topbarTitle');
  const topbarSubtitle = document.getElementById('topbarSubtitle');

  if (vista === 'drive') {
    tabChat.classList.remove('active');
    tabDrive.classList.add('active');
    viewChat.style.display = 'none';
    viewDrive.style.display = 'flex';
    sidebarChatHeader.style.display = 'none';
    topbarTitle.textContent = '🗂️ CasaOS Soberano';
    topbarSubtitle.textContent = '| Almacén y Carpetas Compartidas C++20';
    CargarArchivos(currentDrivePath);
  } else {
    tabDrive.classList.remove('active');
    tabChat.classList.add('active');
    viewDrive.style.display = 'none';
    viewChat.style.display = 'flex';
    sidebarChatHeader.style.display = 'block';
    topbarTitle.textContent = '🦅 Raven GPT';
    topbarSubtitle.textContent = '| Nodo Clínico Privado';
  }
}

function FormatBytes(bytes) {
  if (bytes === 0) return '0 B';
  const k = 1024;
  const sizes = ['B', 'KB', 'MB', 'GB', 'TB'];
  const i = Math.floor(Math.log(bytes) / Math.log(k));
  return parseFloat((bytes / Math.pow(k, i)).toFixed(2)) + ' ' + sizes[i];
}

function FormatDate(secs) {
  if (!secs) return '-';
  const d = new Date(secs * 1000);
  return d.toLocaleDateString() + ' ' + d.toLocaleTimeString([], { hour: '2-digit', minute: '2-digit' });
}

function CargarArchivos(subpath = '') {
  currentDrivePath = subpath;
  const token = localStorage.getItem('raven_token');
  
  // Actualizar migas de pan
  RenderBreadcrumbs(subpath);

  const listEl = document.getElementById('driveFileList');
  listEl.innerHTML = `<tr><td colspan="4" style="text-align:center; padding:20px; color:var(--text-muted);">Cargando directorio soberano...</td></tr>`;

  fetch(`/api/files?path=${encodeURIComponent(subpath)}`, {
    headers: { 'Authorization': 'Bearer ' + token }
  })
  .then(res => res.json())
  .then(data => {
    if (!data.items || data.items.length === 0) {
      listEl.innerHTML = `<tr><td colspan="4" style="text-align:center; padding:30px; color:var(--text-muted);">Carpeta vacía. Puedes subir archivos o crear nuevas subcarpetas.</td></tr>`;
      return;
    }

    // Ordenar: primero carpetas, luego archivos
    data.items.sort((a, b) => {
      if (a.is_dir && !b.is_dir) return -1;
      if (!a.is_dir && b.is_dir) return 1;
      return a.name.localeCompare(b.name);
    });

    let html = '';
    data.items.forEach(item => {
      const itemRelPath = subpath ? (subpath + '/' + item.name) : item.name;
      const icon = item.is_dir ? '📁' : '📄';
      const sizeStr = item.is_dir ? 'Carpeta' : FormatBytes(item.size);
      const dateStr = FormatDate(item.mtime);

      html += `
        <tr>
          <td>
            ${item.is_dir 
              ? `<span class="item-link" onclick="NavegarCarpeta('${itemRelPath}')">${icon} <b>${item.name}</b></span>`
              : `<span class="item-link" style="color:var(--text-main);" onclick="DescargarArchivo('${itemRelPath}')">${icon} ${item.name}</span>`
            }
          </td>
          <td style="color:var(--text-muted);">${sizeStr}</td>
          <td style="color:var(--text-muted); font-size:12px;">${dateStr}</td>
          <td style="text-align:right;">
            ${!item.is_dir 
              ? `<button class="btn-item-action" onclick="DescargarArchivo('${itemRelPath}')" title="Descargar">⬇️</button>`
              : ''
            }
            <button class="btn-item-action btn-item-delete" onclick="EliminarElemento('${itemRelPath}')" title="Eliminar">🗑️</button>
          </td>
        </tr>
      `;
    });
    listEl.innerHTML = html;
  })
  .catch(err => {
    listEl.innerHTML = `<tr><td colspan="4" style="color:#ef4444; padding:20px;">Error leyendo carpeta: ${err.message}</td></tr>`;
  });
}

function RenderBreadcrumbs(subpath) {
  const container = document.getElementById('driveBreadcrumbs');
  let html = `<span class="crumb" onclick="NavegarCarpeta('')">📁 Raíz</span>`;
  
  if (subpath) {
    const parts = subpath.split('/').filter(p => p.length > 0);
    let accum = '';
    parts.forEach((p, idx) => {
      accum += (idx === 0 ? '' : '/') + p;
      const currentAccum = accum;
      html += ` <span style="color:var(--border-color);">/</span> <span class="crumb" onclick="NavegarCarpeta('${currentAccum}')">${p}</span>`;
    });
  }
  container.innerHTML = html;
}

function NavegarCarpeta(subpath) {
  CargarArchivos(subpath);
}

function DescargarArchivo(subpath) {
  const token = localStorage.getItem('raven_token');
  const url = `/api/files/download?path=${encodeURIComponent(subpath)}`;
  
  fetch(url, {
    headers: { 'Authorization': 'Bearer ' + token }
  })
  .then(res => {
    if (!res.ok) throw new Error('Error al descargar');
    return res.blob();
  })
  .then(blob => {
    const a = document.createElement('a');
    a.href = window.URL.createObjectURL(blob);
    a.download = subpath.split('/').pop();
    document.body.appendChild(a);
    a.click();
    a.remove();
  })
  .catch(err => alert('No se pudo descargar el archivo: ' + err.message));
}

function SubirArchivo(input) {
  if (!input.files || input.files.length === 0) return;
  const file = input.files[0];
  const token = localStorage.getItem('raven_token');
  const url = `/api/files/upload?path=${encodeURIComponent(currentDrivePath)}&filename=${encodeURIComponent(file.name)}`;

  const reader = new FileReader();
  reader.onload = function(e) {
    const arrayBuffer = e.target.result;
    fetch(url, {
      method: 'POST',
      headers: {
        'Authorization': 'Bearer ' + token,
        'Content-Type': 'application/octet-stream'
      },
      body: arrayBuffer
    })
    .then(res => res.json())
    .then(data => {
      if (data.status) {
        CargarArchivos(currentDrivePath);
      } else {
        alert('Error al subir: ' + (data.message || 'Error desconocido'));
      }
    })
    .catch(err => alert('Error de red: ' + err.message));
  };
  reader.readAsArrayBuffer(file);
  input.value = '';
}

function CrearCarpetaModal() {
  const name = prompt('Nombre de la nueva carpeta:');
  if (!name || !name.trim()) return;

  const token = localStorage.getItem('raven_token');
  fetch('/api/files/mkdir', {
    method: 'POST',
    headers: {
      'Content-Type': 'application/json',
      'Authorization': 'Bearer ' + token
    },
    body: JSON.stringify({
      path: currentDrivePath,
      name: name.trim()
    })
  })
  .then(res => res.json())
  .then(data => {
    if (data.status) {
      CargarArchivos(currentDrivePath);
    } else {
      alert('Error creando carpeta: ' + (data.message || 'Error desconocido'));
    }
  })
  .catch(err => alert('Error de red: ' + err.message));
}

function EliminarElemento(subpath) {
  if (!confirm(`¿Estás seguro de que deseas eliminar permanentemente:\n${subpath}?`)) return;

  const token = localStorage.getItem('raven_token');
  fetch(`/api/files?path=${encodeURIComponent(subpath)}`, {
    method: 'DELETE',
    headers: { 'Authorization': 'Bearer ' + token }
  })
  .then(res => res.json())
  .then(data => {
    if (data.status) {
      CargarArchivos(currentDrivePath);
    } else {
      alert('Error eliminando: ' + (data.message || 'Error desconocido'));
    }
  })
  .catch(err => alert('Error de red: ' + err.message));
}
