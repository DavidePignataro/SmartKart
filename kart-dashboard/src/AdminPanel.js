import React, { useState } from 'react';
import axios from 'axios';
// Importa gli stili che aggiungeremo dopo in App.css
import './App.css'; 

// ⚠️ INCOLLA QUI L'URL DI BASE DELLA TUA API (SENZA /dati)
const API_BASE_URL = "https://z5q2t3ivq9.execute-api.eu-north-1.amazonaws.com/V1";

function AdminPanel() {
  // Stati per gestire gli input del form e i messaggi
  const [deviceId, setDeviceId] = useState('Kart_Test_F5'); // Valore di default per comodità
  const [pressure, setPressure] = useState(3.5);
  const [loading, setLoading] = useState(false);
  const [message, setMessage] = useState(''); // Per i messaggi di successo o errore

  // Funzione chiamata quando si preme il pulsante
  const handleSendCommand = async () => {
    if (!deviceId) {
      setMessage('Errore: Inserire un ID dispositivxo.');
      return;
    }
    
    setLoading(true);
    setMessage('');

    // Costruiamo l'URL di comando (come in Postman)
    const commandUrl = `${API_BASE_URL}/kart/${deviceId}/command`;
    
    // Costruiamo il body (il comando JSON)
    const commandBody = {
      "set_pressione_benzina": parseFloat(pressure) // Assicuriamoci sia un numero
    };

    try {
      // Usiamo axios.post per inviare il comando
      const response = await axios.post(commandUrl, commandBody);
      
      // Mostriamo il messaggio di successo dalla nostra Lambda
      setMessage(`Successo: ${response.data.message}`);

    } catch (err) {
      console.error("Errore invio comando: ", err);
      // Mostriamo un messaggio di errore
      const errorMsg = err.response?.data?.error || err.message;
      setMessage(`Errore: ${errorMsg}`);
    } finally {
      setLoading(false); // Finiamo il caricamento
    }
  };

  return (
    <div className="admin-panel">
      <h2>Pannello Comandi (Attuazione Manuale)</h2>
      <div className="form-group">
        <label>ID Dispositivo (Kart):</label>
        <input 
          type="text" 
          value={deviceId} 
          onChange={(e) => setDeviceId(e.target.value)}
          placeholder="es. Kart_Test_F5"
        />
      </div>
      <div className="form-group">
        <label>Pressione Benzina Desiderata:</label>
        <input 
          type="number" 
          step="0.1" 
          value={pressure} 
          onChange={(e) => setPressure(e.target.value)}
        />
      </div>
      <button onClick={handleSendCommand} disabled={loading}>
        {loading ? 'Invio in corso...' : 'Invia Comando Pressione'}
      </button>

      {/* Mostra il messaggio di successo o errore */}
      {message && (
        <p className={`feedback-message ${message.startsWith('Errore') ? 'error' : 'success'}`}>
          {message}
        </p>
      )}
    </div>
  );
}

export default AdminPanel;